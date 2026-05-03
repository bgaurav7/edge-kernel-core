#!/usr/bin/env python3
"""
Download EdgeMMEval dataset from HuggingFace.
Run from the project root: python3 scripts/download_edgemmeval.py

After running, rebuild the Android app so the copy tasks bundle
the dataset into assets/datasets/edgemmeval/.
"""

import requests
import os
from pathlib import Path

BASE = "https://huggingface.co/datasets/CortexSwarm/EdgeMMEval/resolve/main/data/test"
API  = "https://huggingface.co/api/datasets/CortexSwarm/EdgeMMEval/tree/main/data/test"
DEST = Path("samples/shared/datasets/edgemmeval")


def download(url: str, dest: Path) -> None:
    dest.parent.mkdir(parents=True, exist_ok=True)
    if dest.exists():
        return
    r = requests.get(url, timeout=60)
    r.raise_for_status()
    dest.write_bytes(r.content)
    print(f"  {dest.name}  ({len(r.content):,} bytes)")


def main() -> None:
    print("Downloading EdgeMMEval dataset…")

    # metadata.jsonl
    download(f"{BASE}/metadata.jsonl", DEST / "metadata.jsonl")

    # Images
    try:
        img_items = requests.get(f"{API}/images", timeout=30).json()
        for item in img_items:
            fname = item["path"].replace("data/test/", "")
            if fname.endswith((".jpg", ".png", ".jpeg", ".webp")):
                download(f"{BASE}/{fname}", DEST / fname)
    except Exception as e:
        print(f"  Warning: could not list images: {e}")

    # Audio
    try:
        aud_items = requests.get(f"{API}/audio", timeout=30).json()
        for item in aud_items:
            fname = item["path"].replace("data/test/", "")
            if fname.endswith((".wav", ".mp3", ".ogg", ".flac")):
                download(f"{BASE}/{fname}", DEST / fname)
    except Exception as e:
        print(f"  Warning: could not list audio: {e}")

    # Count results
    jsonl  = DEST / "metadata.jsonl"
    images = list((DEST / "images").glob("*")) if (DEST / "images").exists() else []
    audio  = list((DEST / "audio").glob("*"))  if (DEST / "audio").exists()  else []

    samples = len(jsonl.read_text().splitlines()) if jsonl.exists() else 0
    print(f"\nEdgeMMEval dataset ready.")
    print(f"  {samples} samples in metadata.jsonl")
    print(f"  {len(images)} image files")
    print(f"  {len(audio)} audio files")
    print(f"\nRebuild the Android app to bundle the dataset into assets.")


if __name__ == "__main__":
    main()
