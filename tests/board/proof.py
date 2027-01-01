#!/usr/bin/env python3
"""THROWAWAY: counts what a hosted engine renders, and can keep it from ever resting. proof.py <folder with hosted_engine.h>"""
import re
import sys

root = sys.argv[1]


def edit(name, *changes):
    with open(f"{root}/{name}", encoding="utf-8") as file:
        text = file.read()
    for old, new in changes:
        assert text.count(old) == 1, (name, old, text.count(old))
        text = text.replace(old, new)
    with open(f"{root}/{name}", "w", encoding="utf-8") as file:
        file.write(text)


edit(
    "hosted_engine.h",
    ("#include <cstddef>\n", "#include <cstddef>\n#include <cstdio>\n#include <cstdlib>\n"),
    ("namespace hosted {\n", "namespace hosted {\ninline unsigned long long proofFrames = 0;\ninline unsigned proofCalls = 0;\n"
     "inline bool proofPlayed = false;\ninline bool const proofNeverRests = std::getenv(\"PROOF_NEVER_RESTS\") != nullptr;\n"),
)
edit("hosted_slot.h", ("return engine_ != nullptr && engine_->sounding(); }",
                       "return engine_ != nullptr && (engine_->sounding() || (proofNeverRests && proofPlayed)); }"))
COUNT = "\tproofFrames += frames;\n\tproofCalls++;\n"
edit(
    "fm18p_hosted.cpp",
    ("void Fm18p::noteOn(int32_t note, int32_t velocity) {\n",
     "void Fm18p::noteOn(int32_t note, int32_t velocity) {\n\tproofPlayed = true;\n"
     '\tstd::fprintf(stderr, "PROOF on %d frames %llu calls %u ticks %u left %u lfo %08x rang %d\\n", int(note), proofFrames, proofCalls, '
     "unsigned(engine_.ticks), unsigned(engine_.tick_left), unsigned(engine_.lfo.phase), int(rang_));\n"),
    ("void Fm18p::renderAdd(int32_t* stereo, size_t frames) {\n", "void Fm18p::renderAdd(int32_t* stereo, size_t frames) {\n" + COUNT),
)
edit(
    "mini/mini_hosted.cpp",
    ("void Mini::noteOn(int32_t note, int32_t velocity) {\n",
     "void Mini::noteOn(int32_t note, int32_t velocity) {\n\tproofPlayed = true;\n"
     '\tstd::fprintf(stderr, "PROOF on %d frames %llu calls %u contour %.6f ladder %.6f loud %.6f\\n", int(note), proofFrames, proofCalls, '
     "double(filter_.level), double(stage_[3]), double(loud_));\n"),
    ("void Mini::renderAdd(int32_t* stereo, size_t frames) {\n", "void Mini::renderAdd(int32_t* stereo, size_t frames) {\n" + COUNT),
)
