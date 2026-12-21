# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
#
# Authors:
#	Nyabsi <nyabsi@sovellus.cc>

# This script is used to setup the Borealis development environment.
#
#   source env.sh    enables it, so make runs in the container
#   source env.sh    again disables it

if [ -n "${BASH_VERSION:-}" ] && [ "${BASH_SOURCE[0]}" = "$0" ]; then
	echo "env.sh has to be sourced:  source env.sh" >&2
	exit 1
fi

_borealis_dir="$(cd "$(dirname "${BASH_SOURCE[0]:-$0}")" && pwd)"
_borealis_image="borealis-dev:atfe-23.1.0"

# Docker if it works, otherwise Podman.
_borealis_engine() {
	if [ -n "${BOREALIS_ENGINE:-}" ]; then
		echo "$BOREALIS_ENGINE"
	elif command -v docker >/dev/null 2>&1 && docker info >/dev/null 2>&1; then
		echo docker
	elif command -v podman >/dev/null 2>&1; then
		echo podman
	else
		echo "env.sh: neither docker nor podman works here" >&2
		return 1
	fi
}

# make, in the container, in the same folder as here.
_borealis_make() {
	local engine where
	local tty=() user=() pass=()

	engine="$(_borealis_engine)" || return 1

	case "$PWD/" in
	"$_borealis_dir"/*)
		where="/work/firmware${PWD#"$_borealis_dir"}"
		;;
	*)
		where=/work/firmware
		;;
	esac

	if [ -t 0 ] && [ -t 1 ]; then
		tty=(-t)
	fi

	# Files written in the container belong to you, not to root.
	if [ "$engine" = podman ]; then
		user=(--userns=keep-id)
	else
		user=(--user "$(id -u):$(id -g)")
	fi

	# A fixed build time, for builds that must come out byte for byte the same.
	if [ -n "${SOURCE_DATE_EPOCH:-}" ]; then
		pass=(-e SOURCE_DATE_EPOCH)
	fi

	"$engine" run --rm -i "${tty[@]}" "${user[@]}" "${pass[@]}" \
		--security-opt label=disable \
		-v "$_borealis_dir":/work/firmware -w "$where" \
		"$_borealis_image" make "$@"
}

if [ -n "${BOREALIS_DEVENV:-}" ]; then
	unset -f make
	PS1="${_borealis_ps1:-$PS1}"
	unset BOREALIS_DEVENV _borealis_ps1
	echo "env.sh: disabled"
else
	_borealis_e="$(_borealis_engine)" || return 1

	# The first time, build the image (downloads the compiler once).
	if ! "$_borealis_e" image inspect "$_borealis_image" >/dev/null 2>&1; then
		"$_borealis_e" build -t "$_borealis_image" "$_borealis_dir" || return 1
	fi
	unset _borealis_e

	make() { _borealis_make "$@"; }

	_borealis_ps1="${PS1:-}"
	PS1="(borealis) ${PS1:-}"
	export BOREALIS_DEVENV="$_borealis_image"
	echo "env.sh: enabled"
fi
