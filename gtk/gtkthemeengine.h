/* GTK - theme engines for GTK 3
 *
 * GTK 2 drew its widgets through theme engines. GTK 3 draws them from CSS
 * alone since 3.14, which cannot draw what a desktop's own theme files hold.
 * With GTK3_THEME_ENGINE=/path/to/module.so, the module supplies the theme's
 * CSS (sizes, colors, fonts), and is offered every CSS box and gtk_render_*()
 * call before GTK draws it. GTK_THEME turns this off.
 *
 * The module exports
 *   int gtk_theme_engine_init (int abi);
 *       Nonzero when it can be used.
 *   int gtk_theme_engine_draw (cairo_t *cr, const GtkThemePart *part,
 *                              double x, double y, double width, double height);
 *       What it has drawn, as GTK_THEME_DREW_* flags; GTK draws the rest.
 *   char *gtk_theme_engine_css (void);
 *       Optional: the theme, freed with g_free(). Asked for again when the
 *       setting "gtk-theme-name" is notified.
 *   void gtk_theme_engine_settings (GtkSettings *settings);
 *       Optional: may change a new display's settings, before there are widgets.
 *   void gtk_theme_engine_show (GtkWidget *window);
 *       Optional: a window is about to be measured and shown. Here an engine
 *       can set what is neither in the CSS nor a setting.
 *
 * With an engine, windows keep the window manager's frame under X11: a title
 * bar of the application's own becomes a strip below it, without buttons.
 * Spin buttons have their arrows one above the other.
 */
#ifndef __GTK_THEME_ENGINE_H__
#define __GTK_THEME_ENGINE_H__

#include <gtk/gtk.h>

G_BEGIN_DECLS

#define GTK_THEME_ENGINE_ABI 2

typedef enum {
  GTK_THEME_PART_BOX,         /* a CSS box: its background and border */
  GTK_THEME_PART_OUTLINE,     /* the box's focus */
  GTK_THEME_PART_BACKGROUND,  /* gtk_render_background() and so on */
  GTK_THEME_PART_FRAME,
  GTK_THEME_PART_CHECK,
  GTK_THEME_PART_OPTION,
  GTK_THEME_PART_ARROW,       /* with angle */
  GTK_THEME_PART_SLIDER,      /* with orientation */
  GTK_THEME_PART_ACTIVITY,
  GTK_THEME_PART_EXTENSION,   /* with gap_side */
  GTK_THEME_PART_FOCUS,
  GTK_THEME_PART_EXPANDER,
  GTK_THEME_PART_HANDLE,
  GTK_THEME_PART_LINE
} GtkThemePartKind;

enum {
  GTK_THEME_DREW_BOX = 1,     /* not the CSS background and border */
  GTK_THEME_DREW_CONTENT = 2  /* nor what the box draws in itself, such as its icon */
};

typedef struct {
  int abi;
  GtkThemePartKind kind;
  GtkWidget *widget;       /* that the box belongs to; may be NULL */
  const char *name;        /* of the CSS node */
  const char *path;        /* from the top one, with classes: "window.background/box/button.text-button" */
  GtkStateFlags state;
  GtkJunctionSides junction;
  double angle;
  GtkOrientation orientation;
  GtkPositionType gap_side;
  gboolean first, last;    /* of the visible nodes in its parent */
  GdkRGBA color;           /* what the CSS, the application's too, says: the text */
  GdkRGBA background;      /* transparent where it says nothing */
  gboolean picture;        /* there is a background-image */
} GtkThemePart;

/* GTK's own side */
void      _gtk_theme_engine_load   (void);
gboolean  _gtk_theme_engine_active (void);
/* Whether windows on DISPLAY have the window manager's frame, whatever title bar they set */
gboolean  _gtk_theme_engine_frames (GdkDisplay *display);
char *    _gtk_theme_engine_css    (void);
void      _gtk_theme_engine_settings (GtkSettings *settings);
void      _gtk_theme_engine_show   (GtkWidget *window);
int       _gtk_theme_engine_draw   (gpointer node, GtkThemePartKind kind, cairo_t *cr,
                                    double x, double y, double width, double height,
                                    double angle, int orientation, int gap_side);

G_END_DECLS

#endif
