#pragma once
#include "client.hpp"
#include "ddi.hpp"

Client* umd_client(Handle dev);
u32 umd_context(Handle dev);
void umd_resource_info(Handle res, u32& id, u32& width, u32& height, u32& format, Slice& mem);
void fill_video_funcs(void** t, int count);
