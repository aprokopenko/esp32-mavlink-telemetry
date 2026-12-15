#pragma once
// Log task: calls begin() once and then poll() of each registered sink.

#include "frame.h"
#include <FS.h>

// frames: the frame stream for the sinks. One reader now (see FrameQueue).
bool logTaskStart(FrameSource& frames, fs::FS& logs);
