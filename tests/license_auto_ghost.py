#!/usr/bin/env python3
"""Check that Auto ghost (Off / Latest / Best) saves and reloads license test ghosts across runs."""

import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile


# B-1 (acceleration and braking in Demio with real countdown start):
# Full gas for 970 frames then full brake passes in ~10.133 s; 990 frames passes slower (~10.532 s).
FAST_PASS = "wait90,cross,wait10,gas=1,wait970,release,brake=1,wait300,release,wait240,quit"
SLOW_PASS = "wait90,cross,wait10,gas=1,wait990,release,brake=1,wait300,release,wait240,quit"


def run_b1(app: Path, disc: Path, data_dir: Path, mode: str, keys: str) -> str:
    env = {k: v for k, v in os.environ.items() if not k.startswith(("GT3R_", "GT4R_"))}
    env.update(
        SDL_AUDIODRIVER="dummy",
        GT4R_NET_LOOPBACK="1",
        GT4R_WINDOW="640x360",
        GT4R_DATA_DIR=str(data_dir),
        GT4R_RACE="course=testcourse_100m,car=demio_glx_99,race=l0b0001,menus=license",
    )
    (data_dir / "config.ini").write_text(f"[game]\nspec_ii_notice = agreed\n\n[replays]\nauto_ghost = {mode}\n")
    run = subprocess.run(
        [app, disc, "--screen", "race", "--headless", "--fast",
         "--keys", keys, "--shot-frame", "999999", "--shot", data_dir / "unused.png"],
        cwd=data_dir, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=180,
    )
    out = run.stdout.decode(errors="replace")
    if run.returncode:
        raise RuntimeError(out[-2000:])
    log_path = data_dir / "gt4r.log"
    return log_path.read_text(errors="replace") if log_path.exists() else out


def find_ghost_file(data_dir: Path) -> Path | None:
    matches = list(data_dir.glob("**/replays/ghosts/license_l0b0001.ghost"))
    return matches[0] if matches else None


def saved_ms(log: str) -> int | None:
    m = re.findall(r"auto ghost saved \(license_l0b0001, (\d+) ms,", log)
    return int(m[-1]) if m else None


def loaded_ms(log: str) -> int | None:
    m = re.findall(r"auto ghost loaded \(license_l0b0001, (\d+) ms\)", log)
    return int(m[-1]) if m else None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disc", type=Path, help="Gran Turismo 4 disc (retail or Spec II)")
    parser.add_argument("--build", type=Path, default=Path("build"))
    args = parser.parse_args()
    app = args.build.resolve() / "gt4r"
    disc = args.disc.resolve(strict=True)

    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)

        # 1. Off: no ghost file created.
        log_off = run_b1(app, disc, root, "off", FAST_PASS)
        assert find_ghost_file(root) is None, f"auto_ghost=off unexpectedly wrote a ghost file\n{log_off[-1500:]}"

        # 2. Latest (fast run): creates ghost file immediately on pass.
        log_fast = run_b1(app, disc, root, "latest", FAST_PASS)
        ghost = find_ghost_file(root)
        assert ghost is not None and ghost.stat().st_size > 0, f"Latest mode did not save ghost\n{log_fast[-1500:]}"
        fast_t = saved_ms(log_fast)
        assert fast_t is not None and fast_t > 0, f"Missing saved time in log\n{log_fast[-1500:]}"
        fast_bytes = ghost.read_bytes()

        # 3. Best (slower run in fresh process): auto-loads fast ghost and does NOT overwrite it.
        log_best_slow = run_b1(app, disc, root, "best", SLOW_PASS)
        assert loaded_ms(log_best_slow) == fast_t, f"Best mode did not reload fast ghost ({fast_t} ms)\n{log_best_slow[-1500:]}"
        assert f"the ghost's lap of {fast_t} ms starts" in log_best_slow, f"Loaded ghost did not run on track\n{log_best_slow[-1500:]}"
        assert saved_ms(log_best_slow) is None, f"Best mode overwrote faster ghost with slower run\n{log_best_slow[-1500:]}"
        assert ghost.read_bytes() == fast_bytes, "Best mode changed ghost bytes on slower run"

        # 4. Latest (slower run in fresh process): auto-loads fast ghost AND overwrites with slower latest run.
        log_latest_slow = run_b1(app, disc, root, "latest", SLOW_PASS)
        assert loaded_ms(log_latest_slow) == fast_t, f"Latest mode did not reload prior ghost ({fast_t} ms)\n{log_latest_slow[-1500:]}"
        slow_t = saved_ms(log_latest_slow)
        assert slow_t is not None and slow_t > fast_t, f"Latest mode did not save slower run (fast={fast_t}, slow={slow_t})\n{log_latest_slow[-1500:]}"
        assert f"best lap {fast_t} ms" in log_latest_slow, "Latest replaced the manual best lap"
        assert ghost.read_bytes() != fast_bytes, "Latest mode did not update ghost bytes"

        # 5. Next visit under Latest: reloads the slower latest run.
        log_reload_slow = run_b1(app, disc, root, "latest", "wait90,quit")
        assert loaded_ms(log_reload_slow) == slow_t, f"Did not reload latest ghost ({slow_t} ms)\n{log_reload_slow[-1500:]}"

    print(f"License auto ghost passed (fast={fast_t} ms, slow={slow_t} ms; Off, Best, and Latest verified)")


if __name__ == "__main__":
    main()
