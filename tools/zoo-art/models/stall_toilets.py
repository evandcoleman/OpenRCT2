"""The toilets stall (M20): built from its parts in stall_parts.py by stall_model.py."""
from models.stall_model import build_stall


def build():
    build_stall("stall_toilets")


def pose(objs, animation, frame, frames):
    """Static."""
