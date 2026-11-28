"""The reptile house (M26, D-3746): the exhibit-house shell in its theme (house_parts.THEMES["reptile"])."""
from models import house


def build():
    return house.build_theme("reptile")


pose = house.pose
