#pragma once
// FC link task: the only writer of the frame stream.
// Reads bytes from the ByteLink, parses MAVLink 2, pushes each frame to the FrameQueue.

#include "byte_link.h"
#include "frame_queue.h"

// Starts the task. The objects must live for the full program run.
bool fcLinkTaskStart(ByteLink& link, FrameQueue& frames);
