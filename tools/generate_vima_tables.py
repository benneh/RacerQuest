"""Extract VIMA tables from pinned LGPL FFmpeg n7.1.1 sources."""
import hashlib
from build import ROOT
def source(name,expected):
    raw=(ROOT/"research/ffmpeg-sanm"/name).read_bytes()
    if hashlib.sha256(raw).hexdigest()!=expected:raise RuntimeError("Unexpected "+name)
    return raw.decode()
vima=source("vima.c","762a3411887847b20d4eea77ee252fd5e00903aaab08be6e9eba113713be7da1")
adpcm=source("adpcm_data.c","47ba6b4638586c34d6f34eaf27e1925a51c1e9a8cc2ae2666e2cb7cdf4638181")
license=vima[:vima.index('/**')]
tables=vima[vima.index('static const uint8_t size_table'):vima.index('static av_cold void predict_table_init')]
start=adpcm.index('const int16_t ff_adpcm_step_table')
steps=adpcm[start:adpcm.index('};',start)+2]
out=license+"""
// Step table copyright (c) 2001-2003 The FFmpeg project, same LGPL license.
// Generated from FFmpeg n7.1.1; standalone C++ namespace/includes only.
#pragma once
#include <cstdint>
namespace rq::vima {
"""+tables+steps+"\n}\n"
(ROOT/"native/vima_tables.hpp").write_text(out)
