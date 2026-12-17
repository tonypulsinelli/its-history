"""ith_cine_sequences -- bake the canonical cinematic scenes into Level Sequences (A game by Apoth/TP).

Cinematics studio, CIN-05. *** UNTESTED IN UE until the PC runner logs a pass.

Reads SourceArt/Cinematics/Baked/<Scene>.json (written by its_history_cinematics_bake, see
Docs/Studios/cinematics.md "Sequencer bake") and, for each scene, creates or overwrites
/Game/ItsHistory/Cinematics/Sequences/LS_ITH_<Scene>:
  - a spawnable CineCameraActor (filmback 24.89 mm wide, manual focus) with
      transform keys per frame (every 2nd frame for long scenes; cut frames always kept),
      CurrentFocalLength keys (focal = 0.5 * sensorWidth / tan(fov / 2), fov horizontal),
      CurrentAperture and FocusSettings.ManualFocusDistance keys;
  - a Camera Cut track on that camera;
  - a Fade track when the scene has fade;
  - one marked frame per cue, label = cue id.
Letterbox and echo are not keyed (no native track): they stay in the JSON for UI/VFX.
The runtime still plays the live plans (Libs/Cinematics); these are for look-dev and proof shots.

Runs as a commandlet (UnrealEditor-Cmd <uproject> -run=pythonscript -script=...): no Slate,
no viewport, no actors spawned in a level. Every Sequencer call that changed across UE 5.x is
wrapped, and a failure is logged with the scene name and the API that failed.

Prints, last: ITH_CINE_SEQ made=<n> failed=<n>
Report: Game/Saved/ITH/Cinematics/ith_cine_sequences.json, copied to <ITH_RUNNER_OUT>/Cinematics/.

Run: runner run_script Game/Scripts/ith_cine_sequences.py, or the Output Log:
     py "<repo>/SourceArt/Cinematics/Editor/ith_cine_sequences.py"
"""
from __future__ import annotations

import glob
import json
import math
import os

try:  # inside the editor
    import unreal  # type: ignore
except ImportError:  # tests
    unreal = None

HERE = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.environ.get("ITH_REPO_ROOT") or os.path.join(HERE, "..", "..", ".."))
BAKED_DIR = os.path.join(REPO_ROOT, "SourceArt", "Cinematics", "Baked")
SAVED_DIR = os.path.join(REPO_ROOT, "Game", "Saved", "ITH", "Cinematics")
SEQ_ROOT = "/Game/ItsHistory/Cinematics/Sequences"

SENSOR_WIDTH_MM = 24.89
SENSOR_HEIGHT_MM = 14.0  # 16:9 with the width above
LARGE_SCENE_FRAMES = 400  # longer scenes are keyed every 2nd frame
DEFAULT_TICK_RATE = (24000, 1)

_problems = []


def log(msg):
    if unreal is not None:
        unreal.log("[ITH-CIN] " + msg)
    else:
        print("[ITH-CIN] " + msg)


def warn(msg):
    _problems.append(msg)
    if unreal is not None:
        unreal.log_warning("[ITH-CIN] " + msg)
    else:
        print("[ITH-CIN] WARNING: " + msg)


# ---- pure helpers (unit-tested without Unreal) -------------------------------------------

def load_scene(path):
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


def asset_name(scene_name):
    return "LS_ITH_" + scene_name


def focal_length_mm(fov_deg, sensor_width_mm=SENSOR_WIDTH_MM):
    """Horizontal FOV (degrees) to a CineCamera focal length (mm) for this filmback width."""
    fov = min(max(float(fov_deg), 1.0), 170.0)
    return 0.5 * sensor_width_mm / math.tan(math.radians(fov) * 0.5)


def unwrap_degrees(values):
    """Remove 360-degree jumps so interpolating keys never spins the long way round."""
    out = []
    for v in values:
        if out:
            prev = out[-1]
            v = v + 360.0 * round((prev - v) / 360.0)
        out.append(v)
    return out


def seconds_to_frame(t, fps):
    return int(math.floor(t * fps + 0.5))


def display_to_tick(frame, fps, tick_rate=DEFAULT_TICK_RATE):
    """A display-rate frame to tick resolution (marked frames are stored in ticks)."""
    num, den = tick_rate
    return int(round(frame * num / (den * fps)))


def rows(scene):
    """The frames as dicts keyed by the scene's columns."""
    cols = scene["columns"]
    return [dict(zip(cols, r)) for r in scene["frames"]]


def key_step(scene):
    return 2 if len(scene["frames"]) > LARGE_SCENE_FRAMES else 1


def cut_frames(scene):
    fps = scene["fps"]
    return sorted({seconds_to_frame(c, fps) for c in scene.get("cuts", [])})


def scene_keys(scene, step=None):
    """The keys to write, in frame order. Each key: frame (display rate), location (x, y, z),
    rotation (roll, pitch, yaw; yaw unwrapped), focal, aperture, focus, fade (or None),
    constant (True on the key right before a cut: hold, then jump)."""
    fps = scene["fps"]
    step = step or key_step(scene)
    data = rows(scene)
    last = len(data) - 1
    cuts = set(cut_frames(scene))
    keep = set(range(0, last + 1, step)) | {last}
    for c in cuts:
        if 0 < c <= last:
            keep |= {c, c - 1}
    yaws = unwrap_degrees([r["yaw"] for r in data])
    keys = []
    for i in sorted(keep):
        r = data[i]
        keys.append({
            "frame": seconds_to_frame(r["t"], fps) if "t" in r else i,
            "location": (r["x"], r["y"], r["z"]),
            "rotation": (r.get("roll", 0.0), r["pitch"], yaws[i]),
            "focal": focal_length_mm(r["fov"]),
            "aperture": r["fstop"],
            "focus": r["focusCm"],
            "fade": r.get("fade"),
            "constant": (i + 1) in cuts,
        })
    return keys


def cue_markers(scene):
    """(display frame, label) per cue, in time order; label = cue id."""
    fps = scene["fps"]
    return [(seconds_to_frame(c["time"], fps), c["id"]) for c in scene.get("cues", [])]


def end_frame(scene):
    """Exclusive playback end (display rate)."""
    return seconds_to_frame(scene["duration"], scene["fps"]) + 1


def baked_files(baked_dir=BAKED_DIR):
    return sorted(glob.glob(os.path.join(baked_dir, "*.json")))


def out_dirs():
    dirs = [SAVED_DIR]
    extra = os.environ.get("ITH_RUNNER_OUT")
    if extra:
        dirs.append(os.path.join(extra, "Cinematics"))
    return dirs


def write_report(doc, name="ith_cine_sequences.json"):
    written = []
    for d in out_dirs():
        try:
            os.makedirs(d, exist_ok=True)
            path = os.path.join(d, name)
            with open(path, "w", encoding="utf-8", newline="\n") as f:
                json.dump(doc, f, indent=2, sort_keys=True)
                f.write("\n")
            written.append(path)
        except OSError as exc:
            warn("report %s: %s" % (d, exc))
    return written


# ---- Unreal (editor / commandlet only) ---------------------------------------------------

class SeqError(Exception):
    pass


def _try(what, *fns):
    """Call each fn until one works; raise SeqError naming `what` if none does."""
    errors = []
    for fn in fns:
        try:
            return fn()
        except Exception as exc:  # noqa: BLE001 -- the editor API raises plain Exception
            errors.append(str(exc))
    raise SeqError("%s failed: %s" % (what, " | ".join(errors)))


def _add_key(channel, frame, value, constant=False):
    fn = unreal.FrameNumber(frame)
    interp = unreal.MovieSceneKeyInterpolation.CONSTANT if constant else unreal.MovieSceneKeyInterpolation.LINEAR
    _try("channel.add_key",
         lambda: channel.add_key(fn, value, 0.0, unreal.MovieSceneTimeUnit.DISPLAY_RATE, interp),
         lambda: channel.add_key(fn, value, interpolation=interp),
         lambda: channel.add_key(fn, value))


def _channels(section):
    return list(_try("section.get_all_channels",
                     lambda: section.get_all_channels(),
                     lambda: section.get_channels_by_type(unreal.MovieSceneScriptingFloatChannel)))


def _set_range(section, start, end):
    _try("section.set_range",
         lambda: section.set_range(start, end),
         lambda: (section.set_start_frame(start), section.set_end_frame(end)))


def _add_root_track(seq, cls):
    return _try("add_track(%s)" % cls.__name__,
                lambda: seq.add_track(cls),
                lambda: seq.add_master_track(cls))


def _float_track(binding, prop_name, prop_path, start, end, keys, value_of):
    track = _try("add_track(MovieSceneFloatTrack %s)" % prop_name,
                 lambda: binding.add_track(unreal.MovieSceneFloatTrack))
    _try("set_property_name_and_path(%s)" % prop_name, lambda: track.set_property_name_and_path(prop_name, prop_path))
    section = track.add_section()
    _set_range(section, start, end)
    ch = _channels(section)[0]
    for k in keys:
        _add_key(ch, k["frame"], float(value_of(k)), k["constant"])


def _transform_channels(section):
    chans = _channels(section)
    by_name = {}
    for c in chans:
        try:
            by_name[str(c.get_name())] = c
        except Exception:  # noqa: BLE001
            pass
    names = ["Location.X", "Location.Y", "Location.Z", "Rotation.X", "Rotation.Y", "Rotation.Z"]
    if all(n in by_name for n in names):
        return [by_name[n] for n in names]
    # Fallback: UE's order is Location XYZ, Rotation XYZ (roll, pitch, yaw), Scale XYZ.
    if len(chans) < 6:
        raise SeqError("transform section has %d channels" % len(chans))
    warn("transform channels not found by name (%s); using index order" % sorted(by_name))
    return chans[:6]


def _prepare_template(binding):
    cam = _try("binding.get_object_template", lambda: binding.get_object_template())
    comp = _try("get_cine_camera_component", lambda: cam.get_cine_camera_component())
    try:
        fb = comp.get_editor_property("filmback")
        fb.sensor_width = SENSOR_WIDTH_MM
        fb.sensor_height = SENSOR_HEIGHT_MM
        comp.set_editor_property("filmback", fb)
    except Exception as exc:  # noqa: BLE001
        warn("filmback: %s" % exc)
    try:
        fs = comp.get_editor_property("focus_settings")
        fs.focus_method = unreal.CameraFocusMethod.MANUAL
        comp.set_editor_property("focus_settings", fs)
    except Exception as exc:  # noqa: BLE001
        warn("focus_settings: %s" % exc)
    return comp


def _new_sequence(name):
    path = SEQ_ROOT + "/" + name
    eal = unreal.EditorAssetLibrary
    if eal.does_asset_exist(path):
        if not eal.delete_asset(path):
            raise SeqError("delete_asset(%s) failed" % path)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    seq = tools.create_asset(name, SEQ_ROOT, unreal.LevelSequence, unreal.LevelSequenceFactoryNew())
    if seq is None:
        raise SeqError("create_asset(%s) returned None" % path)
    return seq, path


def build_sequence(scene):
    name = asset_name(scene["scene"])
    fps = int(scene["fps"])
    keys = scene_keys(scene)
    end = end_frame(scene)
    seq, path = _new_sequence(name)

    _try("set_display_rate", lambda: seq.set_display_rate(unreal.FrameRate(fps, 1)))
    _try("set_playback_start", lambda: seq.set_playback_start(0))
    _try("set_playback_end", lambda: seq.set_playback_end(end))
    try:
        seq.set_view_range_start(-0.5)
        seq.set_view_range_end(end / float(fps) + 0.5)
    except Exception:  # noqa: BLE001 -- cosmetic only
        pass

    # Camera: spawnable CineCameraActor, transform track.
    cam = _try("add_spawnable_from_class(CineCameraActor)",
               lambda: seq.add_spawnable_from_class(unreal.CineCameraActor))
    try:
        cam.set_display_name("Cam_" + scene["scene"])
    except Exception:  # noqa: BLE001
        pass
    comp = _prepare_template(cam)
    tr = _try("add_track(MovieScene3DTransformTrack)", lambda: cam.add_track(unreal.MovieScene3DTransformTrack))
    sec = tr.add_section()
    _set_range(sec, 0, end)
    chans = _transform_channels(sec)
    for k in keys:
        vals = list(k["location"]) + list(k["rotation"])
        for ch, v in zip(chans, vals):
            _add_key(ch, k["frame"], float(v), k["constant"])

    # Lens: a possessable for the template's CineCameraComponent, parented to the camera.
    comp_binding = _try("add_possessable(CineCameraComponent)", lambda: seq.add_possessable(comp))
    _try("set_parent", lambda: comp_binding.set_parent(cam))
    _float_track(comp_binding, "CurrentFocalLength", "CurrentFocalLength", 0, end, keys, lambda k: k["focal"])
    _float_track(comp_binding, "CurrentAperture", "CurrentAperture", 0, end, keys, lambda k: k["aperture"])
    _float_track(comp_binding, "ManualFocusDistance", "FocusSettings.ManualFocusDistance", 0, end, keys,
                 lambda k: k["focus"])

    # Camera cut.
    cut_track = _add_root_track(seq, unreal.MovieSceneCameraCutTrack)
    cut_sec = cut_track.add_section()
    _set_range(cut_sec, 0, end)
    binding_id = _try("camera binding id",
                      lambda: seq.get_portable_binding_id(seq, cam),
                      lambda: seq.get_binding_id(cam),
                      lambda: seq.make_binding_id(cam, unreal.MovieSceneObjectBindingSpace.LOCAL))
    _try("set_camera_binding_id", lambda: cut_sec.set_camera_binding_id(binding_id))

    # Fade.
    if any(k["fade"] is not None for k in keys):
        fade = _add_root_track(seq, unreal.MovieSceneFadeTrack)
        fsec = fade.add_section()
        _set_range(fsec, 0, end)
        ch = _channels(fsec)[0]
        for k in keys:
            if k["fade"] is not None:
                _add_key(ch, k["frame"], float(k["fade"]), k["constant"])

    # Cues as marked frames (stored in tick resolution).
    tick = DEFAULT_TICK_RATE
    try:
        tr_ = seq.get_tick_rate()
        tick = (int(tr_.numerator), int(tr_.denominator))
    except Exception:  # noqa: BLE001
        warn("%s: get_tick_rate failed, assuming %d/%d" % (name, tick[0], tick[1]))
    markers = 0
    for frame, label in cue_markers(scene):
        try:
            mf = unreal.MovieSceneMarkedFrame()
            mf.set_editor_property("label", label)
            mf.set_editor_property("frame_number", unreal.FrameNumber(display_to_tick(frame, fps, tick)))
            _try("add_marked_frame",
                 lambda: seq.add_marked_frame(mf),
                 lambda: unreal.MovieSceneSequenceExtensions.add_marked_frame(seq, mf))
            markers += 1
        except Exception as exc:  # noqa: BLE001
            warn("%s: cue %s at %d: %s" % (name, label, frame, exc))

    if not unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False):
        raise SeqError("save_asset(%s) failed" % path)
    return {"asset": path, "keys": len(keys), "end": end, "markers": markers}


def main():
    files = baked_files()
    report = {"baked_dir": BAKED_DIR, "made": [], "failed": [], "warnings": []}
    if not files:
        warn("no baked scenes in %s (run its_history_cinematics_bake --out there)" % BAKED_DIR)
    for path in files:
        scene_name = os.path.splitext(os.path.basename(path))[0]
        try:
            scene = load_scene(path)
            info = build_sequence(scene)
            info["scene"] = scene_name
            report["made"].append(info)
            log("made %s (%d keys, %d frames, %d cues)" % (info["asset"], info["keys"], info["end"], info["markers"]))
        except Exception as exc:  # noqa: BLE001
            report["failed"].append({"scene": scene_name, "error": str(exc)})
            warn("FAILED %s: %s" % (scene_name, exc))
    report["warnings"] = list(_problems)
    summary = "ITH_CINE_SEQ made=%d failed=%d" % (len(report["made"]), len(report["failed"]))
    report["summary"] = summary
    for p in write_report(report):
        log("report " + p)
    log(summary)
    return report


if __name__ == "__main__":
    if unreal is None:
        print("ith_cine_sequences: run inside Unreal (UnrealEditor-Cmd -run=pythonscript); "
              "tests: python3 SourceArt/Cinematics/Editor/test_ith_cine_sequences.py")
    else:
        main()
