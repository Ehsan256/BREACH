"""Validate the retained heads on their new complete bodies."""
from pathlib import Path
import runpy

if __name__ == "__main__":
    runpy.run_path(str(Path(__file__).resolve().parents[1]/"infected_bodies/check_bodies.py"),run_name="__main__")
