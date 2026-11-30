#!/usr/bin/env bash
# The scenario pack (M31 S8, D-3809): each recipe's layout (tools/zoo-layout/make_fictional.py) into data/zoo/fictional,
# then its park (`openrct2-cli zoo buildpark`) into data/zoo/scenarios.
#
#     tools/zoo-layout/build_pack.sh --all                 every recipe in data/zoo/recipes
#     tools/zoo-layout/build_pack.sh <recipe.json ...>     just these
#
# OPENRCT2_CLI names the command-line build (default: build/openrct2-cli). ZooScenarioPack.ShippedParkMatchesTheBuilder
# fails when a committed park is stale.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cli="${OPENRCT2_CLI:-$root/build/openrct2-cli}"
layouts="$root/data/zoo/fictional"
parks="$root/data/zoo/scenarios"

usage() {
    sed -n '2,8p' "$0" | sed 's/^# \{0,1\}//' >&2
    exit 2
}

if [[ $# -eq 0 ]]; then
    usage
fi
if [[ "$1" == "--all" ]]; then
    [[ $# -eq 1 ]] || usage
    recipes=("$root"/data/zoo/recipes/*.json)
else
    recipes=("$@")
fi
if [[ ! -x "$cli" ]]; then
    echo "build_pack.sh: no openrct2-cli at $cli (build it, or set OPENRCT2_CLI)" >&2
    exit 1
fi

python3 -I "$root/tools/zoo-layout/make_fictional.py" "${recipes[@]}" "$layouts"
for recipe in "${recipes[@]}"; do
    id="$(basename "$recipe" .json)"
    "$cli" zoo buildpark "$layouts/$id.json" "$parks/$id.park"
    echo "$id: wrote data/zoo/scenarios/$id.park"
done
