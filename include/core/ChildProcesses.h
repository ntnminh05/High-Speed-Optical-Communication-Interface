#pragma once
#include "concurrency/SharedRingBuffer.h"

namespace childprocs {

int cameraDummyMain();  // returns exit code
int lidarDummyMain();   // returns exit code
int controllerCommsMain();
int OWClinkMain();
} 
