"""The bird house (M26, D-3746): the exhibit-house shell in its theme (house_parts.THEMES["bird"])."""
from models import house


def build():
    return house.build_theme("bird")


pose = house.pose
