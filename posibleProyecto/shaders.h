#pragma once
#include "global.h"

extern const char* vertexSrc;
extern const char* depthFragmentSrc;

GLuint createShaderProgram(const char* vertex, const char* fragment);

std::string makeLightingFragmentSource(int shadowLimit);
GLuint setShaders(const char* lightingFragment);
