"""The small mammal house (M26, D-3746): the exhibit-house shell in its theme (house_parts.THEMES["small_mammal"])."""
from models import house


def build():
    return house.build_theme("small_mammal")


pose = house.pose
