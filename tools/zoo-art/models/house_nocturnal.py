"""The nocturnal house (M26, D-3746): the exhibit-house shell in its theme (house_parts.THEMES["nocturnal"])."""
from models import house


def build():
    return house.build_theme("nocturnal")


pose = house.pose
