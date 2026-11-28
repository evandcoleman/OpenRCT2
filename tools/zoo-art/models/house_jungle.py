"""The jungle house (M26, D-3746): the exhibit-house shell in its theme (house_parts.THEMES["jungle"])."""
from models import house


def build():
    return house.build_theme("jungle")


pose = house.pose
