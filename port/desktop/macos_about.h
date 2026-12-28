/* macOS: the app's own About window (macos_about.m). */
#ifndef MACOS_ABOUT_H
#define MACOS_ABOUT_H

/* After SDL_Init: points the menu item "About crack" (SDL's app menu) at the About window. version = the build
 * version (crack_version). Outside the app bundle (no About.plist) it does nothing: the standard panel stays. */
void macos_about_install(const char *version);

#endif
