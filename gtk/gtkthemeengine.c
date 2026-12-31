/* GTK - theme engines for GTK 3; see gtkthemeengine.h */
#include "config.h"

#include "gtkthemeengine.h"
#include "gtkcssnodeprivate.h"
#include "gtkcsswidgetnodeprivate.h"
#include "gtkcssarrayvalueprivate.h"
#include "gtkcssimagevalueprivate.h"
#include "gtkcssrgbavalueprivate.h"
#include "gtkcssstyleprivate.h"

#ifdef GDK_WINDOWING_X11
#include <gdk/gdkx.h>
#endif

#include <gmodule.h>
#include <string.h>

typedef int    (* InitFunc) (int abi);
typedef int    (* DrawFunc) (cairo_t *cr, const GtkThemePart *part, double x, double y, double width, double height);
typedef char * (* CssFunc)  (void);
typedef void   (* SettingsFunc) (GtkSettings *settings);
typedef void   (* ShowFunc) (GtkWidget *window);

static DrawFunc engine_draw;
static CssFunc engine_css;
static SettingsFunc engine_settings;
static ShowFunc engine_show;

void
_gtk_theme_engine_load (void)
{
  static gboolean loaded;
  const char *path = g_getenv ("GTK3_THEME_ENGINE");
  gpointer init = NULL, draw = NULL, css = NULL, settings = NULL, show = NULL;
  GModule *module;

  if (loaded)
    return;
  loaded = TRUE;

  if (!path || !*path || g_getenv ("GTK_THEME"))
    return;

  module = g_module_open (path, G_MODULE_BIND_LOCAL);
  if (!module)
    {
      g_warning ("GTK3_THEME_ENGINE: %s", g_module_error ());
      return;
    }

  if (!g_module_symbol (module, "gtk_theme_engine_init", &init) ||
      !g_module_symbol (module, "gtk_theme_engine_draw", &draw) ||
      !((InitFunc) init) (GTK_THEME_ENGINE_ABI))
    {
      g_module_close (module);
      return;
    }

  g_module_make_resident (module);
  if (g_module_symbol (module, "gtk_theme_engine_css", &css))
    engine_css = (CssFunc) css;
  if (g_module_symbol (module, "gtk_theme_engine_settings", &settings))
    engine_settings = (SettingsFunc) settings;
  if (g_module_symbol (module, "gtk_theme_engine_show", &show))
    engine_show = (ShowFunc) show;
  engine_draw = (DrawFunc) draw;
}

gboolean
_gtk_theme_engine_active (void)
{
  return engine_draw != NULL;
}

gboolean
_gtk_theme_engine_frames (GdkDisplay *display)
{
#ifdef GDK_WINDOWING_X11
  return engine_draw != NULL && GDK_IS_X11_DISPLAY (display);
#else
  return FALSE;
#endif
}

void
_gtk_theme_engine_settings (GtkSettings *settings)
{
  if (engine_settings)
    engine_settings (settings);
}

void
_gtk_theme_engine_show (GtkWidget *window)
{
  if (engine_show)
    engine_show (window);
}

char *
_gtk_theme_engine_css (void)
{
  return engine_css ? engine_css () : NULL;
}

/* "name.class1.class2" */
static void
append_node (GString    *path,
             GtkCssNode *node)
{
  const char *name = gtk_css_node_get_name (node);
  const GQuark *classes;
  guint n, i;

  g_string_append (path, name ? name : "*");
  classes = gtk_css_node_list_classes (node, &n);
  for (i = 0; i < n; i++)
    {
      g_string_append_c (path, '.');
      g_string_append (path, g_quark_to_string (classes[i]));
    }
}

int
_gtk_theme_engine_draw (gpointer          cssnode,
                        GtkThemePartKind  kind,
                        cairo_t          *cr,
                        double            x,
                        double            y,
                        double            width,
                        double            height,
                        double            angle,
                        int               orientation,
                        int               gap_side)
{
  GtkCssNode *node = cssnode, *chain[32], *n;
  GtkCssStyle *style;
  GtkThemePart part = { GTK_THEME_ENGINE_ABI, kind, };
  GString *path;
  int depth = 0, drew;

  if (!engine_draw || !node)
    return 0;

  for (n = node; n && depth < G_N_ELEMENTS (chain); n = gtk_css_node_get_parent (n))
    {
      chain[depth++] = n;
      if (!part.widget && GTK_IS_CSS_WIDGET_NODE (n))
        part.widget = gtk_css_widget_node_get_widget (GTK_CSS_WIDGET_NODE (n));
    }

  path = g_string_sized_new (160);
  while (depth > 0)
    {
      append_node (path, chain[--depth]);
      if (depth)
        g_string_append_c (path, '/');
    }

  part.name = gtk_css_node_get_name (node);
  part.path = path->str;
  part.state = gtk_css_node_get_state (node);
  part.junction = gtk_css_node_get_junction_sides (node);
  part.angle = angle;
  part.orientation = orientation;
  part.gap_side = gap_side;
  for (n = gtk_css_node_get_previous_sibling (node); n && !gtk_css_node_get_visible (n); )
    n = gtk_css_node_get_previous_sibling (n);
  part.first = n == NULL;
  for (n = gtk_css_node_get_next_sibling (node); n && !gtk_css_node_get_visible (n); )
    n = gtk_css_node_get_next_sibling (n);
  part.last = n == NULL;

  style = gtk_css_node_get_style (node);
  part.color = *_gtk_css_rgba_value_get_rgba (gtk_css_style_get_value (style, GTK_CSS_PROPERTY_COLOR));
  part.background = *_gtk_css_rgba_value_get_rgba (gtk_css_style_get_value (style, GTK_CSS_PROPERTY_BACKGROUND_COLOR));
  part.picture = _gtk_css_image_value_get_image (_gtk_css_array_value_get_nth (gtk_css_style_get_value (style, GTK_CSS_PROPERTY_BACKGROUND_IMAGE), 0)) != NULL;

  cairo_save (cr);
  drew = engine_draw (cr, &part, x, y, width, height);
  cairo_restore (cr);
  g_string_free (path, TRUE);

  return drew;
}
