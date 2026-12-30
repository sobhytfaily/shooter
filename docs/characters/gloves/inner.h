// inner.h : what forge.cpp and make.cpp share
#pragma once
#include "glove.h"
#include "stuff.h"
float solid(V3 p, int model, bool coarse); V3 grad(V3 p, int model, bool coarse, float e);
Mesh net(int model, float cell, V3 lo = { -7.2f,-7.2f,-5.2f }, V3 hi = { 20.8f,9.8f,7.4f });
