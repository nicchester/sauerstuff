// standalone_check.h: (modified) build guard for the standalone server.
//
// The dedicated server (built with -DSTANDALONE) must not depend on SDL or
// OpenGL, so that it builds on headless and exotic systems that have neither.
// This header is included at the end of the main headers; if anything has
// pulled in an SDL or OpenGL header by then, the build fails here.
//
// Deliberately has no include guard so it re-checks at every inclusion point.

#ifdef STANDALONE
  #if defined(SDL_h_) || defined(_SDL_H) || defined(SDL_VERSION)
    #error "STANDALONE server build must not include SDL headers"
  #endif
  #if defined(__gl_h_) || defined(__GL_H__) || defined(GL_VERSION_1_1) || defined(__glext_h_)
    #error "STANDALONE server build must not include OpenGL headers"
  #endif
#endif
