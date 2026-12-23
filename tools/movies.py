#!/usr/bin/env python3
"""Converts the game's movies for the PS Vita, from your own copy of the game.

    python3 -I tools/movies.py MOVIES_DIR OUT_DIR [--ffmpeg PATH]

MOVIES_DIR is the PC game's Movies folder: sierralogo.bik, foxlogo.bik,
lithLogo.bik and ltLogo.bik, the four opening logos and the only movies the
game names. Each becomes NAME.mp4 in OUT_DIR: H.264 (Main, level 3.1, 4:2:0,
BT.601) and AAC at 48 kHz, which the Vita's own decoder plays
(vita/platform/video/bink_vita.cpp). Pictures keep their size, shape and
rate; black is added up to the next multiple of 16 when a side is not one,
and pictures above 1280 x 720 are made smaller.

Then: python3 -I tools/vita_deploy.py movies OUT_DIR

A movie that is not there is skipped, as the PC game skips it. Needs FFmpeg
with libx264. The movies stay out of the repository.
"""

import argparse
import json
import os
import shutil
import subprocess
import sys

NAMES = ["sierralogo", "foxlogo", "lithlogo", "ltlogo"]


def probe(ffprobe, path):
    out = subprocess.run([ffprobe, "-v", "error", "-count_packets", "-show_streams", "-of", "json", path],
                         check=True, capture_output=True).stdout
    streams = json.loads(out)["streams"]
    video = next(s for s in streams if s["codec_type"] == "video")
    return video, any(s["codec_type"] == "audio" for s in streams)


def convert(ffmpeg, src, dst, sound):
    size = ("scale='min(iw,1280)':'min(ih,720)':force_original_aspect_ratio=decrease,"
            "pad='ceil(iw/16)*16':'ceil(ih/16)*16':(ow-iw)/2:(oh-ih)/2,setsar=1")
    cmd = [ffmpeg, "-hide_banner", "-loglevel", "error", "-nostdin", "-y", "-i", src, "-map", "0:v:0"]
    if sound:
        cmd += ["-map", "0:a:0", "-c:a", "aac", "-b:a", "192k", "-ar", "48000", "-ac", "2"]
    cmd += ["-vf", size + ",scale=out_color_matrix=bt601:out_range=tv", "-fps_mode", "passthrough",
            "-c:v", "libx264", "-preset", "slow", "-crf", "16", "-profile:v", "main", "-level:v", "3.1",
            "-pix_fmt", "yuv420p", "-colorspace", "smpte170m", "-color_primaries", "smpte170m",
            "-color_trc", "smpte170m", "-color_range", "tv", "-movflags", "+faststart", "-f", "mp4", dst]
    subprocess.run(cmd, check=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("movies")
    ap.add_argument("out")
    ap.add_argument("--ffmpeg", default="ffmpeg")
    a = ap.parse_args()
    ffmpeg, ffprobe = shutil.which(a.ffmpeg), shutil.which("ffprobe")
    if not ffmpeg or not ffprobe:
        sys.exit("FFmpeg (with ffprobe) not found")
    found = {os.path.splitext(n)[0].lower(): os.path.join(a.movies, n)
             for n in os.listdir(a.movies) if n.lower().endswith(".bik")}
    os.makedirs(a.out, exist_ok=True)
    done = 0
    for name in NAMES:
        src = found.get(name)
        if not src:
            print(name + ".bik: not there, skipped")
            continue
        dst = os.path.join(a.out, name + ".mp4")
        before, sound = probe(ffprobe, src)
        convert(ffmpeg, src, dst + ".part", sound)
        after, _ = probe(ffprobe, dst + ".part")
        if before["nb_read_packets"] != after["nb_read_packets"]:
            sys.exit("%s: %s pictures became %s" % (name, before["nb_read_packets"], after["nb_read_packets"]))
        os.replace(dst + ".part", dst)
        print("%s.mp4: %dx%d, %s pictures%s, %d KB" % (name, after["width"], after["height"],
              after["nb_read_packets"], "" if sound else ", no sound", os.path.getsize(dst) // 1024))
        done += 1
    if not done:
        sys.exit("no movie of the game in " + a.movies)


if __name__ == "__main__":
    main()
