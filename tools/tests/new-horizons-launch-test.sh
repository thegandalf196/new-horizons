#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Uses synthetic empty assets and a shell stub only. NEVER invokes a game binary.
set -euo pipefail
launcher=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)/new-horizons-launch.sh
export NH_PYTHON=${NH_PYTHON:-$(command -v python3)}
tmp=$(mktemp -d)
cleanup_release_files=()
cleanup_done_files=()
cleanup_launcher_pids=()
cleanup() {
	local file pid attempt
	for file in "${cleanup_release_files[@]}"; do
		: > "$file"
	done
	for pid in "${cleanup_launcher_pids[@]}"; do
		if kill -0 "$pid" 2>/dev/null; then
			kill -TERM "$pid" 2>/dev/null || true
		fi
	done
	for pid in "${cleanup_launcher_pids[@]}"; do
		wait "$pid" 2>/dev/null || true
	done
	for file in "${cleanup_done_files[@]}"; do
		for ((attempt = 0; attempt < 200; ++attempt)); do
			[[ -f $file ]] && break
			sleep 0.05
		done
	done
	rm -rf -- "$tmp"
}
trap cleanup EXIT
forget_launcher() {
	local target=$1 pid
	local remaining=()
	for pid in "${cleanup_launcher_pids[@]}"; do
		[[ $pid == "$target" ]] || remaining+=("$pid")
	done
	cleanup_launcher_pids=("${remaining[@]}")
}
wait_for_file() {
	local file=$1 attempts=${2:-200} attempt
	for ((attempt = 0; attempt < attempts; ++attempt)); do
		[[ -f $file ]] && return 0
		sleep 0.05
	done
	return 1
}
engine="$tmp/engine with spaces"
assets="$tmp/purchaser's installation"
profile="$tmp/NH writable profile"
mkdir -p -- "$engine/config" "$engine/scripts/damage" "$engine/Mods/vcmi" \
	"$engine/Mods/unwanted" "$engine/Mods/noncurated-fixture" "$assets/dAtA" "$assets/MAPS" "$assets/mp3" \
	"$assets/Mods/unwanted" "$tmp/inherited/vcmi/Mods/unwanted"
touch -- "$engine/config/filesystem.json" "$engine/scripts/damage/damageCalculator.lua" \
	"$engine/Mods/vcmi/mod.json" "$engine/libvcmi.so" \
	"$assets/dAtA/H3BITMAP.LOD" "$assets/dAtA/h3sprite.lod"
for archive in H3BITMAP.LOD h3sprite.lod h3ab_bmp.lod h3ab_spr.lod; do
	printf synthetic > "$assets/dAtA/$archive"
done
cat > "$engine/new-horizons" <<'STUB'
#!/usr/bin/env bash
set -euo pipefail
[[ $# -ge 1 && $1 == --nointro ]]
shift
if [[ -n ${REPORT_FIXTURE_RECEIPT:-} ]]; then
	case ${1:-} in
		--report-bug|--REPORT-BUG|--report-b)
			[[ $# == 2 ]]
			report_session=$2;;
		--report-bug=*|--REPORT-BUG=*|--report-b=*)
			[[ $# == 1 ]]
			report_session=${1#*=};;
		''|--)
			[[ $# == 0 || ( $# == 1 && $1 == -- ) ]]
			printf 'play\n' >> "$REPORT_FIXTURE_RECEIPT"
			if [[ ${REPORT_FIXTURE_GAME_PENDING:-0} == 1 ]]; then
				mkdir -p -- "$NH_CRASH_SESSION_DIR"
				: > "$NH_CRASH_SESSION_DIR/pending"
			fi
			exit "${REPORT_FIXTURE_GAME_EXIT:-0}";;
	esac
	printf 'report:%s\n' "$report_session" >> "$REPORT_FIXTURE_RECEIPT"
	if [[ ${REPORT_FIXTURE_REPORT_PENDING:-0} == 1 ]]; then
		mkdir -p -- "$NH_CRASH_SESSION_DIR"
		: > "$NH_CRASH_SESSION_DIR/pending"
	fi
	if [[ ${REPORT_FIXTURE_DISMISS:-0} == 1 ]]; then
		rm -f -- "$REPORT_FIXTURE_PENDING/pending"
	fi
	exit "${REPORT_FIXTURE_REPORT_EXIT:-0}"
fi
if [[ -n ${EXPECTED_TESTMAP:-} ]]; then
	[[ $# == 3 && $1 == --testmap && $2 == "$EXPECTED_TESTMAP" && $3 == --disable-video ]]
else
	[[ $# == 0 ]]
fi
# Mimic EntryPoint's argv[0]-based chdir without running VCMI.
cd -- "$(dirname -- "$0")"
[[ -e new-horizons && ! -e vcmiclient && -e config && -d Mods ]]
if [[ ${EXPECTED_SCRIPTS:-1} == 1 ]]; then
	[[ -L scripts && -r scripts/damage/damageCalculator.lua ]]
	[[ $(readlink -- scripts) == "$EXPECTED_ENGINE/scripts" ]]
else
	[[ ! -e scripts && ! -L scripts ]]
fi
[[ -e Mods/vcmi/mod.json && ! -e Mods/unwanted && ! -e Mods/noncurated-fixture ]]
if [[ ${EXPECTED_COMMANDS:-0} == 1 ]]; then
	[[ -e Mods/new-horizons/mod.json && -d Mods/new-horizons/Images ]]
	[[ $(readlink -- Mods/new-horizons) == "$EXPECTED_ENGINE/Mods/new-horizons" ]]
else
	[[ ! -e Mods/new-horizons ]]
fi
[[ -e Data/H3BITMAP.LOD && -d Maps && -d Mp3 ]]
[[ $(readlink -- config) == "$EXPECTED_ENGINE/config" ]]
[[ $(readlink -- Data) == "$EXPECTED_ASSETS/dAtA" ]]
[[ $XDG_DATA_HOME == "$EXPECTED_PROFILE/data" ]]
[[ $XDG_CONFIG_HOME == "$EXPECTED_PROFILE/config" ]]
[[ $XDG_CACHE_HOME == "$EXPECTED_PROFILE/cache" ]]
# System MIME/icon data must remain available to GTK without inheriting custom
# desktop roots. EntryPoint's cwd/development mode isolates game resources.
[[ $XDG_DATA_DIRS == /usr/local/share:/usr/share ]]
[[ $LD_LIBRARY_PATH == "$EXPECTED_ENGINE" ]]
[[ -z ${LD_PRELOAD+x} && -z ${LD_AUDIT+x} ]]
[[ ! -e $XDG_DATA_HOME/vcmi/Mods ]]
[[ -d $XDG_DATA_HOME/new-horizons/Saves ]]
# Mounting a root mod does not activate it in VCMI's fresh default preset.
preset="$XDG_CONFIG_HOME/vcmi/modSettings.json"
[[ -f $preset ]]
grep -q '"activePreset": "default"' "$preset"
if [[ ${EXPECTED_COMMANDS:-0} == 1 ]]; then
	grep -Fq '"mods": ["vcmi", "core", "new-horizons"]' "$preset"
else
	grep -Fq '"mods": ["vcmi", "core"]' "$preset"
	! grep -q 'new-horizons' "$preset"
fi
if [[ -n ${LIFETIME_SIGNAL:-} ]]; then
	if [[ ${LIFETIME_CAPTURE_SESSION:-0} == 1 ]]; then
		mkdir -p -- "$NH_CRASH_SESSION_DIR"
		: > "$NH_CRASH_SESSION_DIR/active.lock"
		printf '1\n' > "$NH_CRASH_SESSION_DIR/pending"
		printf 'startup fixture log\n' > "$NH_CRASH_SESSION_DIR/client.log"
	fi
	handle_lifetime_signal() {
		if [[ ${LIFETIME_CAPTURE_SESSION:-0} == late ]]; then
			mkdir -p -- "$NH_CRASH_SESSION_DIR"
			: > "$NH_CRASH_SESSION_DIR/active.lock"
			printf '1\n' > "$NH_CRASH_SESSION_DIR/pending"
			printf 'startup fixture log\n' > "$NH_CRASH_SESSION_DIR/client.log"
		fi
		printf '%s received\n' "$LIFETIME_SIGNAL" > "$LIFETIME_SIGNAL_SEEN"
		if [[ ${LIFETIME_EXIT_ON_SIGNAL:-0} == 1 ]]; then
			[[ -r Data/h3sprite.lod ]]
			printf 'child read Data after signal\n' > "$LIFETIME_READ"
			exit "${LIFETIME_EXIT:-23}"
		fi
	}
	trap handle_lifetime_signal "$LIFETIME_SIGNAL"
	printf '%s\n%s\n%s\n' "$PWD" "$$" "${NH_CRASH_SESSION_DIR:-}" > "$LIFETIME_READY"
	while [[ ! -e $LIFETIME_RELEASE ]]; do sleep 0.05; done
	[[ -r Data/h3sprite.lod ]]
	printf 'child read Data after signal\n' > "$LIFETIME_READ"
	exit "${LIFETIME_EXIT:-23}"
fi
printf 'stub only\n' >> "$STUB_RECEIPT"
printf 'save placeholder\n' > "$XDG_DATA_HOME/new-horizons/Saves/stub-save"
# Mimic Battle Only's late-generated user map, never write purchaser Maps.
mkdir -p -- "$XDG_DATA_HOME/vcmi/Maps"
printf 'synthetic generated map\n' > "$XDG_DATA_HOME/vcmi/Maps/BattleOnlyMode.vmap"
[[ ! -e Maps/BattleOnlyMode.vmap ]]
exit "${STUB_EXIT:-0}"
STUB
chmod +x -- "$engine/new-horizons"
# A packaged entry point must not inherit the developer launcher's build path.
cp -- "$launcher" "$engine/new-horizons-launch.sh"
cp -- "$(dirname -- "$launcher")/Play-New-Horizons.sh" "$engine/Play-New-Horizons.sh"
cp -- "$(dirname -- "$launcher")/linux_assets_setup.py" "$engine/linux_assets_setup.py"
bash "$engine/Play-New-Horizons.sh" --assets "$assets" --profile "$tmp/packaged-profile" --verify-only
[[ ! -e "$tmp/packaged-profile" ]]
export EXPECTED_ENGINE="$engine" EXPECTED_ASSETS="$assets" EXPECTED_PROFILE="$profile"
export STUB_RECEIPT="$tmp/stub-receipt"
export XDG_DATA_HOME="$tmp/inherited" XDG_CONFIG_HOME="$tmp/inherited" XDG_CACHE_HOME="$tmp/inherited"
export XDG_DATA_DIRS="$tmp/inherited"
args=(--client "$engine/new-horizons" --assets "$assets" --profile "$profile")
expect_fail() {
	if bash "$launcher" "$@" > "$tmp/output" 2>&1; then
		printf 'Expected rejection: %s\n' "$*" >&2; exit 1
	fi
}
exercise_reporter_launches() {
	local store="$profile/cache/vcmi/crash-reports" pending receipt status client_hash
	client_hash=$(sha256sum -- "$engine/new-horizons")
	client_hash=${client_hash%% *}
	printf 'NH_CLIENT_FEATURES_V1\nBUG_REPORT_V1_SHA256=%s\n' "$client_hash" > "$engine/new-horizons.features"
	pending="$store/run-1111111111111111"
	receipt="$tmp/report-invocations"
	mkdir -p -- "$pending"
	: > "$pending/pending"
	: > "$receipt"
	REPORT_FIXTURE_RECEIPT="$receipt" bash "$launcher" "${args[@]}" -- --report-bug pending > "$tmp/output"
	[[ $(< "$receipt") == 'report:pending' ]]
	[[ $(wc -l < "$receipt") == 1 ]]

	# Both explicit CLI spellings preserve an exact directory with spaces.
	: > "$receipt"
	REPORT_FIXTURE_RECEIPT="$receipt" bash "$launcher" "${args[@]}" -- --report-bug "$pending" > "$tmp/output"
	[[ $(< "$receipt") == "report:$pending" ]]
	: > "$receipt"
	REPORT_FIXTURE_RECEIPT="$receipt" bash "$launcher" "${args[@]}" -- "--report-bug=$pending" > "$tmp/output"
	[[ $(< "$receipt") == "report:$pending" ]]

	# Boost accepts case-insensitive names and unique long-option prefixes.
	# The fake client enumerates those spellings, while receipt count catches
	# any extra auto-fallback that ran before the explicit request.
	for spelling in --REPORT-BUG --report-b; do
		: > "$receipt"
		REPORT_FIXTURE_RECEIPT="$receipt" bash "$launcher" "${args[@]}" -- "$spelling" pending > "$tmp/output"
		[[ $(< "$receipt") == 'report:pending' ]]
		: > "$receipt"
		REPORT_FIXTURE_RECEIPT="$receipt" bash "$launcher" "${args[@]}" -- "$spelling=$pending" > "$tmp/output"
		[[ $(< "$receipt") == "report:$pending" ]]
	done

	# Bare -- is a client separator, not a reporter option prefix.
	: > "$receipt"
	REPORT_FIXTURE_RECEIPT="$receipt" bash "$launcher" "${args[@]}" -- -- > "$tmp/output"
	[[ $(< "$receipt") == $'report:pending\nplay' ]]

	# A normal Cancel is one form, with no extra play or reporting process.
	: > "$receipt"
	REPORT_FIXTURE_RECEIPT="$receipt" REPORT_FIXTURE_PENDING="$pending" REPORT_FIXTURE_DISMISS=1 \
		bash "$launcher" "${args[@]}" -- --report-bug pending > "$tmp/output"
	[[ $(< "$receipt") == 'report:pending' && ! -e $pending/pending ]]

	# A failed explicitly requested form preserves its status even if a stale
	# marker is present for the launch token; never recursively open a form.
	: > "$pending/pending"
	: > "$receipt"
	status=0
	REPORT_FIXTURE_RECEIPT="$receipt" REPORT_FIXTURE_REPORT_EXIT=134 REPORT_FIXTURE_REPORT_PENDING=1 \
		bash "$launcher" "${args[@]}" -- --report-bug pending > "$tmp/output" || status=$?
	[[ $status == 134 && $(< "$receipt") == 'report:pending' ]]

	# Ordinary play still receives its one pending fallback followed by play,
	# even when the fallback itself fails. Its own status never replaces play.
	: > "$receipt"
	REPORT_FIXTURE_RECEIPT="$receipt" REPORT_FIXTURE_REPORT_EXIT=134 REPORT_FIXTURE_GAME_EXIT=17 \
		bash "$launcher" "${args[@]}" > "$tmp/output" && status=0 || status=$?
	[[ $status == 17 && $(< "$receipt") == $'report:pending\nplay' ]]

	# A genuine game crash keeps its immediate exact-session form and original
	# exit, while failure of that form cannot request a third invocation.
	rm -rf -- "$store"
	: > "$receipt"
	status=0
	REPORT_FIXTURE_RECEIPT="$receipt" REPORT_FIXTURE_GAME_EXIT=139 REPORT_FIXTURE_GAME_PENDING=1 \
		REPORT_FIXTURE_REPORT_EXIT=134 bash "$launcher" "${args[@]}" > "$tmp/output" || status=$?
	[[ $status == 139 && $(wc -l < "$receipt") == 2 ]]
	[[ $(sed -n '1p' "$receipt") == play ]]
	[[ $(sed -n '2p' "$receipt") == "report:$store/run-"* ]]
	[[ $(sed -n '2p' "$receipt") != 'report:pending' ]]
	rm -rf -- "$store"
	mkdir -p -- "$pending"
	: > "$pending/pending"
	# Historical rollback clients have no declaration: leave pending evidence
	# untouched, run play once, and never send an unsupported report option.
	rm -- "$engine/new-horizons.features"
	: > "$receipt"
	REPORT_FIXTURE_RECEIPT="$receipt" bash "$launcher" "${args[@]}" > "$tmp/output"
	[[ $(< "$receipt") == play && -f $pending/pending ]]
	# Explicit report requests remain a user's request, including legacy clients.
	: > "$receipt"
	REPORT_FIXTURE_RECEIPT="$receipt" bash "$launcher" "${args[@]}" -- --report-bug pending > "$tmp/output"
	[[ $(< "$receipt") == report:pending ]]
	for declaration in mismatch oversized nul symlink mixed mixedresources; do
		printf 'NH_CLIENT_FEATURES_V1\nBUG_REPORT_V1_SHA256=%s\n' "$client_hash" > "$engine/new-horizons.features"
		case $declaration in
			mismatch) printf 'NH_CLIENT_FEATURES_V1\nBUG_REPORT_V1_SHA256=%064d\n' 0 > "$engine/new-horizons.features";;
			nul) printf '\0' >> "$engine/new-horizons.features";;
			oversized) printf '%0130d' 0 >> "$engine/new-horizons.features";;
			symlink)
				mv -- "$engine/new-horizons.features" "$tmp/features-target"
				ln -s -- "$tmp/features-target" "$engine/new-horizons.features";;
			mixedresources)
				mkdir -- "$tmp/historical-resources"
				cp -a -- "$engine/config" "$engine/scripts" "$engine/Mods" "$tmp/historical-resources/";;
			mixed)
				printf 'NH_CLIENT_FEATURES_V1\nBUG_REPORT_V1_SHA256=%s\n' "$client_hash" > "$engine/new-horizons.features"
				mkdir -- "$tmp/old-client"
				cp -- "$engine/new-horizons" "$tmp/old-client/new-horizons"
				printf '\n# Older compiled client fixture\n' >> "$tmp/old-client/new-horizons"
				cp -- "$engine/libvcmi.so" "$tmp/old-client/libvcmi.so"
				cp -- "$engine/new-horizons.features" "$tmp/old-client/new-horizons.features";;
		esac
		: > "$receipt"
		if [[ $declaration == mixed ]]; then
			REPORT_FIXTURE_RECEIPT="$receipt" bash "$launcher" "${args[@]}" --client "$tmp/old-client/new-horizons" --resources "$engine" > "$tmp/output"
		elif [[ $declaration == mixedresources ]]; then
			REPORT_FIXTURE_RECEIPT="$receipt" bash "$launcher" "${args[@]}" --resources "$tmp/historical-resources" > "$tmp/output"
		else
			REPORT_FIXTURE_RECEIPT="$receipt" bash "$launcher" "${args[@]}" > "$tmp/output"
		fi
		[[ $(< "$receipt") == play && -f $pending/pending ]]
		rm -- "$engine/new-horizons.features"
	done
	rm -rf -- "$store"
	[[ -z $(find "$profile" -maxdepth 1 -name 'runtime.*' -print) ]]
}

exercise_signal_lifecycle() {
	local signal=$1 exitOnSignal=${2:-0} expectedExit=${3:-23} capture=${4:-0} label ready release seen readFile launchPid
	local childRuntime childPid status
	label=${signal,,}
	[[ $capture == late ]] && label+="-late-capture"
	[[ $exitOnSignal == 1 ]] && label+="-immediate-$expectedExit"
	ready="$tmp/$label.ready"
	release="$tmp/$label.release"
	seen="$tmp/$label.signal-seen"
	readFile="$tmp/$label.read"
	LIFETIME_SIGNAL=$signal LIFETIME_EXIT_ON_SIGNAL=$exitOnSignal LIFETIME_EXIT=$expectedExit LIFETIME_CAPTURE_SESSION=$capture \
		LIFETIME_READY=$ready LIFETIME_RELEASE=$release \
		LIFETIME_SIGNAL_SEEN=$seen LIFETIME_READ=$readFile \
		env --default-signal=INT bash "$launcher" "${args[@]}" \
		> "$tmp/$label.launch-output" 2>&1 &
	launchPid=$!
	cleanup_launcher_pids+=("$launchPid")
	cleanup_release_files+=("$release")
	cleanup_done_files+=("$readFile")
	wait_for_file "$ready" || { printf 'Timed out waiting for %s client.\n' "$signal" >&2; return 1; }
	mapfile -t readyValues < "$ready"
	childRuntime=${readyValues[0]}
	childPid=${readyValues[1]}
	[[ -n $childRuntime && $childPid =~ ^[0-9]+$ ]]
	[[ -L $childRuntime/Data && -r $childRuntime/Data/h3sprite.lod ]]
	kill -s "$signal" "$launchPid"
	wait_for_file "$seen" || { printf 'Client did not receive %s.\n' "$signal" >&2; return 1; }
	[[ $(< "$seen") == "$signal received" ]]
	if [[ $exitOnSignal == 1 ]]; then
		if wait "$launchPid"; then status=0; else status=$?; fi
		forget_launcher "$launchPid"
		[[ $status == "$expectedExit" ]]
		[[ $(< "$readFile") == 'child read Data after signal' ]]
		[[ ! -e $childRuntime ]]
		if [[ $capture != 0 ]]; then
			local session=${readyValues[2]}
			[[ $(< "$session/launcher-cancelled") == NH_LAUNCH_CANCEL_V1 ]]
			[[ $(< "$session/launcher-exit") == $'NH_LAUNCH_EXIT_V1\n'"$expectedExit" ]]
			case $expectedExit in
				129|130|137|143) [[ ! -e $session/pending ]];;
				*) [[ -f $session/pending ]];;
			esac
			[[ $(< "$session/client.log") == 'startup fixture log' ]]
			rm -rf -- "$session"
		fi
		return
	fi
	kill -0 "$launchPid"
	kill -0 "$childPid"
	[[ -L $childRuntime/Data && -r $childRuntime/Data/h3sprite.lod ]]
	[[ -f $profile/.nh-lock ]]
	if bash "$launcher" "${args[@]}" --verify-only > "$tmp/$label.lock-output" 2>&1; then
		printf '%s signal released the profile lock before the client exited.\n' "$signal" >&2
		return 1
	fi
	grep -q 'This NH profile is already in use.' "$tmp/$label.lock-output"
	: > "$release"
	if wait "$launchPid"; then status=0; else status=$?; fi
	forget_launcher "$launchPid"
	[[ $status == 23 ]]
	[[ $(< "$readFile") == 'child read Data after signal' ]]
	[[ ! -e $childRuntime ]]
}
exercise_forced_parent_cancel() {
	local ready="$tmp/forced.ready" release="$tmp/forced.release" seen="$tmp/forced.seen" readFile="$tmp/forced.read"
	local launchPid session status attempt hash receipt="$tmp/forced.report-receipt"
	LIFETIME_SIGNAL=TERM LIFETIME_EXIT_ON_SIGNAL=0 LIFETIME_EXIT=143 LIFETIME_CAPTURE_SESSION=1 \
		LIFETIME_READY=$ready LIFETIME_RELEASE=$release LIFETIME_SIGNAL_SEEN=$seen LIFETIME_READ=$readFile \
		env --default-signal=INT bash "$launcher" "${args[@]}" > "$tmp/forced.output" 2>&1 &
	launchPid=$!
	cleanup_launcher_pids+=("$launchPid")
	cleanup_release_files+=("$release")
	cleanup_done_files+=("$readFile")
	wait_for_file "$ready"
	session=$(sed -n '3p' "$ready")
	kill -TERM "$launchPid"
	wait_for_file "$seen"
	[[ -f $session/launcher-cancelled && -f $session/pending && ! -e $session/launcher-exit ]]
	kill -KILL "$launchPid"
	if wait "$launchPid"; then status=0; else status=$?; fi
	forget_launcher "$launchPid"
	[[ $status == 137 ]]
	: > "$release"
	wait_for_file "$readFile"
	for ((attempt=0; attempt<200; ++attempt)); do
		if flock -n "$profile/.nh-lock" true; then break; fi
		sleep 0.01
	done
	(( attempt < 200 ))
	hash=$(sha256sum -- "$engine/new-horizons"); hash=${hash%% *}
	printf 'NH_CLIENT_FEATURES_V1\nBUG_REPORT_V1_SHA256=%s\n' "$hash" > "$engine/new-horizons.features"
	REPORT_FIXTURE_RECEIPT="$receipt" bash "$launcher" "${args[@]}" > "$tmp/forced.restart"
	[[ $(< "$receipt") == play ]]
	[[ -f $session/pending && -f $session/client.log && ! -e $session/launcher-exit ]]
	# Suppression is only for the owned cancellation, never an unrelated session.
	local unrelated="${session%/*}/run-00000000000000000000000000000000"
	mkdir -p -- "$unrelated"
	printf 'unrelated evidence\n' > "$unrelated/pending"
	: > "$receipt"
	REPORT_FIXTURE_RECEIPT="$receipt" bash "$launcher" "${args[@]}" > "$tmp/forced.unrelated-restart"
	[[ $(sed -n '1p' "$receipt") == report:pending && $(sed -n '2p' "$receipt") == play ]]
	[[ $(< "$unrelated/pending") == 'unrelated evidence' ]]
	rm -rf -- "$session" "$unrelated"
	rm -- "$engine/new-horizons.features"
}
if [[ ${NH_LAUNCHER_REPORT_TESTS_ONLY:-0} == 1 ]]; then
	bash "$launcher" "${args[@]}" > "$tmp/output"
	exercise_reporter_launches
	printf '%s\n' 'PASS: explicit reporter, fallback, Cancel, reporter failure and exact crash status; shell stubs only.'
	exit 0
fi
bash "$launcher" "${args[@]}" --verify-only > "$tmp/output"
[[ ! -e $profile && ! -e $STUB_RECEIPT ]]
expect_fail --verify-only
expect_fail "${args[@]}" --bogus
expect_fail "${args[@]}" --assets
expect_fail "${args[@]}" --profile "$assets/nested" --verify-only
mkdir -- "$profile"
expect_fail "${args[@]}" --verify-only
rmdir -- "$profile"
mv -- "$assets/dAtA/h3sprite.lod" "$tmp/sprite"
expect_fail "${args[@]}" --verify-only
mv -- "$tmp/sprite" "$assets/dAtA/h3sprite.lod"
mkdir -- "$assets/Data"
expect_fail "${args[@]}" --verify-only
rmdir -- "$assets/Data"
mv -- "$engine/Mods/vcmi/mod.json" "$tmp/mod.json"
expect_fail "${args[@]}" --verify-only
mv -- "$tmp/mod.json" "$engine/Mods/vcmi/mod.json"
expect_fail "${args[@]}" --resources "$tmp/missing resources" --verify-only
mv -- "$engine/libvcmi.so" "$tmp/library"
expect_fail "${args[@]}" --verify-only
mv -- "$tmp/library" "$engine/libvcmi.so"
# Re-copying unchanged data after the binary must not be mistaken for a schema
# mismatch. Compatibility is carried by schema/ruleset versions, not mtimes.
touch -- "$engine/config/newHorizonsCapabilities.json"
bash "$launcher" "${args[@]}" --verify-only > "$tmp/output"
# Exercise the launch plumbing exclusively with the synthetic shell stub above.
bash "$launcher" "${args[@]}" > "$tmp/output"
[[ $(wc -l < "$STUB_RECEIPT") == 1 ]]
[[ -e $profile/data/new-horizons/Saves/stub-save ]]
# A native resource package has no scripts directory; no link (including a
# dangling link) may be manufactured. Reusing that profile with a frozen package
# must restore only the scripts actually supplied by that package.
script_receipt="$tmp/script-resource-receipt"
mv -- "$engine/scripts" "$tmp/frozen-script-resources"
EXPECTED_SCRIPTS=0 STUB_RECEIPT="$script_receipt" \
	bash "$launcher" "${args[@]}" --resources "$engine" > "$tmp/output"
[[ $(wc -l < "$script_receipt") == 1 ]]
mv -- "$tmp/frozen-script-resources" "$engine/scripts"
EXPECTED_SCRIPTS=1 STUB_RECEIPT="$script_receipt" \
	bash "$launcher" "${args[@]}" --resources "$engine" > "$tmp/output"
[[ $(wc -l < "$script_receipt") == 2 ]]
[[ -z $(find "$profile" -maxdepth 1 -name 'runtime.*' -print) ]]
touch -- "$profile/data/new-horizons/unexpected"
expect_fail "${args[@]}" --verify-only
rm -- "$profile/data/new-horizons/unexpected"
mv -- "$profile/data/new-horizons/Saves" "$profile/new-saves-preserved"
ln -s -- "$profile/new-saves-preserved" "$profile/data/new-horizons/Saves"
expect_fail "${args[@]}" --verify-only
rm -- "$profile/data/new-horizons/Saves"
touch -- "$profile/data/new-horizons/Saves"
expect_fail "${args[@]}" --verify-only
rm -- "$profile/data/new-horizons/Saves"
mv -- "$profile/new-saves-preserved" "$profile/data/new-horizons/Saves"
[[ $(< "$profile/data/vcmi/Maps/BattleOnlyMode.vmap") == 'synthetic generated map' ]]
[[ -z $(find "$profile" -maxdepth 1 -name 'runtime.*' -print) ]]
bash "$launcher" "${args[@]}" --verify-only > "$tmp/output"
[[ $(wc -l < "$STUB_RECEIPT") == 1 ]]
bash "$launcher" "${args[@]}" > "$tmp/output"
[[ $(wc -l < "$STUB_RECEIPT") == 2 ]]
# Generated Maps is an explicit directory allowance, not another mod/cache root
# or permission to follow a link into the purchaser's read-only Maps directory.
mkdir -- "$profile/data/vcmi/Mods"
expect_fail "${args[@]}" --verify-only
rmdir -- "$profile/data/vcmi/Mods"
mv -- "$profile/data/vcmi/Maps" "$profile/generated-maps-preserved"
ln -s -- "$assets/MAPS" "$profile/data/vcmi/Maps"
expect_fail "${args[@]}" --verify-only
rm -- "$profile/data/vcmi/Maps"
touch -- "$profile/data/vcmi/Maps"
expect_fail "${args[@]}" --verify-only
rm -- "$profile/data/vcmi/Maps"
mv -- "$profile/generated-maps-preserved" "$profile/data/vcmi/Maps"
bash "$launcher" "${args[@]}" --verify-only > "$tmp/output"
status=0
expectedMap="$tmp/Smoke Map.h3m"
EXPECTED_TESTMAP="$expectedMap" STUB_EXIT=17 bash "$launcher" "${args[@]}" --resources "$engine" -- --testmap "$expectedMap" --disable-video > "$tmp/output" || status=$?
[[ $status == 17 ]]
[[ -z $(find "$profile" -maxdepth 1 -name 'runtime.*' -print) ]]
# New candidates must include their curated module, but no arbitrary extra mods.
touch -- "$engine/config/newHorizonsCombat.json"
expect_fail "${args[@]}" --verify-only
mkdir -p -- "$engine/Mods/new-horizons"
touch -- "$engine/Mods/new-horizons/mod.json"
expect_fail "${args[@]}" --verify-only
mkdir -- "$engine/Mods/new-horizons/Images"
mv -- "$engine/config/newHorizonsCombat.json" "$tmp/commands.json"
expect_fail "${args[@]}" --verify-only
mv -- "$tmp/commands.json" "$engine/config/newHorizonsCombat.json"
export EXPECTED_COMMANDS=1
printf '{"activePreset":"unwanted","presets":{"unwanted":{"mods":["unwanted"]}}}\n' > "$profile/config/vcmi/modSettings.json"
printf 'settings sentinel\n' > "$profile/config/vcmi/settings.json"
mkdir -p -- "$profile/data/vcmi/Saves"
printf 'legacy save sentinel\n' > "$profile/data/vcmi/Saves/existing-save"
presetBefore=$(cksum < "$profile/config/vcmi/modSettings.json")
bash "$launcher" "${args[@]}" --verify-only > "$tmp/output"
[[ $(cksum < "$profile/config/vcmi/modSettings.json") == "$presetBefore" ]]
bash "$launcher" "${args[@]}" > "$tmp/output"
[[ $(wc -l < "$STUB_RECEIPT") == 4 ]]
[[ $(< "$profile/config/vcmi/settings.json") == 'settings sentinel' ]]
[[ $(< "$profile/data/vcmi/Saves/existing-save") == 'legacy save sentinel' ]]
! grep -q 'unwanted' "$profile/config/vcmi/modSettings.json"
for signal in TERM HUP INT; do
	exercise_signal_lifecycle "$signal"
done
exercise_signal_lifecycle TERM 1
exercise_signal_lifecycle TERM 1 127
exercise_signal_lifecycle TERM 1 143 1
exercise_signal_lifecycle TERM 1 143 late
exercise_signal_lifecycle INT 1 130 1
exercise_signal_lifecycle HUP 1 129 1
exercise_signal_lifecycle TERM 1 139 1
exercise_signal_lifecycle TERM 1 17 1
exercise_forced_parent_cancel
# Simulate a hard-killed previous launch.  An exact launcher-owned runtime is
# reclaimed after locking; a lookalike with unexpected contents is still refused.
stale=$profile/runtime.A1b2C3d4
mkdir -- "$stale" "$stale/Mods"
ln -s -- "$engine/new-horizons" "$stale/vcmiclient"
ln -s -- "$engine/libvcmi.so" "$stale/libvcmi.so"
ln -s -- "$engine/config" "$stale/config"
ln -s -- "$engine/scripts" "$stale/scripts"
ln -s -- "$engine/Mods/vcmi" "$stale/Mods/vcmi"
ln -s -- "$engine/Mods/new-horizons" "$stale/Mods/new-horizons"
ln -s -- "$assets/dAtA" "$stale/Data"
ln -s -- "$assets/MAPS" "$stale/Maps"
ln -s -- "$assets/mp3" "$stale/Mp3"
# Neither dual client aliases nor unexpected hidden files are safe to reclaim.
ln -s -- "$engine/new-horizons" "$stale/new-horizons"
expect_fail "${args[@]}"
[[ -L $stale/vcmiclient && -L $stale/new-horizons ]]
rm -- "$stale/new-horizons"
printf 'must preserve\n' > "$stale/Mods/.unexpected"
expect_fail "${args[@]}"
[[ $(< "$stale/Mods/.unexpected") == 'must preserve' ]]
rm -- "$stale/Mods/.unexpected"
bash "$launcher" "${args[@]}" > "$tmp/output"
[[ $(wc -l < "$STUB_RECEIPT") == 5 ]]
[[ ! -e $stale ]]
# The current branded layout is reclaimed with the same exact-target contract.
mkdir -- "$stale" "$stale/Mods"
ln -s -- "$engine/new-horizons" "$stale/new-horizons"
ln -s -- "$engine/libvcmi.so" "$stale/libvcmi.so"
ln -s -- "$engine/config" "$stale/config"
ln -s -- "$engine/scripts" "$stale/scripts"
ln -s -- "$engine/Mods/vcmi" "$stale/Mods/vcmi"
ln -s -- "$engine/Mods/new-horizons" "$stale/Mods/new-horizons"
ln -s -- "$assets/dAtA" "$stale/Data"
ln -s -- "$assets/MAPS" "$stale/Maps"
ln -s -- "$assets/mp3" "$stale/Mp3"
bash "$launcher" "${args[@]}" > "$tmp/output"
[[ $(wc -l < "$STUB_RECEIPT") == 6 ]]
[[ ! -e $stale ]]
# A live profile contains runtime symlinks: diagnose its lock before scanning
# those links, and do not truncate/write the lock even during verify-only.
printf 'lock sentinel\n' > "$profile/.nh-lock"
mkdir -- "$profile/runtime.synthetic"
ln -s -- "$assets/dAtA" "$profile/runtime.synthetic/Data"
exec 8< "$profile/.nh-lock"
flock -n 8
for mode in launch verify; do
	if [[ $mode == verify ]]; then
		expect_fail "${args[@]}" --verify-only
	else
		expect_fail "${args[@]}"
	fi
	grep -q 'This NH profile is already in use.' "$tmp/output"
	[[ $(< "$profile/.nh-lock") == 'lock sentinel' ]]
	[[ -L $profile/runtime.synthetic/Data ]]
	[[ $(wc -l < "$STUB_RECEIPT") == 6 ]]
done
flock -u 8
exec 8<&-
# With no live owner, the same symlink must still be rejected, not allowlisted.
expect_fail "${args[@]}" --verify-only
grep -q 'Unexpected symlink in writable profile:' "$tmp/output"
rm -- "$profile/runtime.synthetic/Data"
rmdir -- "$profile/runtime.synthetic"
bash "$launcher" "${args[@]}" --verify-only > "$tmp/output"
[[ $(< "$profile/.nh-lock") == 'lock sentinel' ]]
# Never follow a symlink when opening the lock for the early check.
mv -- "$profile/.nh-lock" "$profile/lock-original"
ln -s -- "$profile/lock-original" "$profile/.nh-lock"
expect_fail "${args[@]}" --verify-only
grep -q 'Unexpected non-regular or symlink profile lock.' "$tmp/output"
[[ $(< "$profile/lock-original") == 'lock sentinel' ]]
rm -- "$profile/.nh-lock"
mv -- "$profile/lock-original" "$profile/.nh-lock"
# Exercise debugger argv/status/log ownership using a stub, never a game or GUI.
mkdir -- "$tmp/debugger-bin"
cat > "$tmp/debugger-bin/gdb" <<'DEBUGGER'
#!/usr/bin/env bash
set -euo pipefail
[[ $1 == --nx && $2 == --batch && $3 == --return-child-result ]]
[[ $4 == -ex && $5 == run && $6 == -ex && $7 == 'thread apply all bt' && $8 == --args ]]
shift 8
printf 'synthetic gdb backtrace log\n'
exec "$@"
DEBUGGER
chmod +x -- "$tmp/debugger-bin/gdb"
debug_path="$tmp/debugger-bin:$PATH"
PATH=$debug_path bash "$launcher" "${args[@]}" --debugger-log "$profile/verify-debug.log" --verify-only > "$tmp/output"
[[ ! -e "$profile/verify-debug.log" ]]
PATH=$debug_path bash "$launcher" "${args[@]}" --debugger-log "$profile/debug.log" > "$tmp/output"
grep -q 'synthetic gdb backtrace log' "$profile/debug.log"
[[ $(stat -c %a "$profile/debug.log") == 600 ]]
[[ -z $(find "$profile" -maxdepth 1 -name 'runtime.*' -print) ]]
expect_fail "${args[@]}" --debugger-log "$profile/debug.log"
expect_fail "${args[@]}" --debugger-log "$tmp/outside.log" --verify-only
[[ ! -e "$tmp/outside.log" ]]
debug_status=0
PATH=$debug_path STUB_EXIT=23 bash "$launcher" "${args[@]}" --debugger-log "$profile/nonzero-debug.log" > "$tmp/output" || debug_status=$?
[[ $debug_status == 23 ]]
[[ -z $(find "$profile" -maxdepth 1 -name 'runtime.*' -print) ]]
# A launch keeps the previous session's client log; only the ten newest stay.
logs="$profile/cache/vcmi"
mkdir -p -- "$logs"
for session in $(seq 1 12); do
	printf 'session %s\n' "$session" > "$logs/VCMI_Client_log.txt"
	touch -d "2026-01-01 00:00:$(printf %02d "$session") UTC" -- "$logs/VCMI_Client_log.txt"
	bash "$launcher" "${args[@]}" > "$tmp/output"
	[[ ! -e $logs/VCMI_Client_log.txt ]]
done
kept=("$logs/previous-logs"/VCMI_Client_log-*.txt)
[[ ${#kept[@]} == 10 && $(stat -c %a "$logs/previous-logs") == 700 ]]
[[ ${kept[0]} == "$logs/previous-logs/VCMI_Client_log-20260101-000003.txt" ]]
grep -qx 'session 3' "${kept[0]}"
grep -qx 'session 12' "${kept[9]}"
# Same-second logs never overwrite each other.
printf 'twin\n' > "$logs/VCMI_Client_log.txt"
touch -d '2026-01-01 00:00:12 UTC' -- "$logs/VCMI_Client_log.txt"
bash "$launcher" "${args[@]}" > "$tmp/output"
grep -qx twin "$logs/previous-logs/VCMI_Client_log-20260101-000012-1.txt"
grep -qx 'session 12' "$logs/previous-logs/VCMI_Client_log-20260101-000012.txt"
kept=("$logs/previous-logs"/VCMI_Client_log-*.txt)
[[ ${#kept[@]} == 10 && ! -e $logs/previous-logs/VCMI_Client_log-20260101-000003.txt ]]
# Path checks and empty logs leave everything in place.
printf 'current\n' > "$logs/VCMI_Client_log.txt"
bash "$launcher" "${args[@]}" --verify-only > "$tmp/output"
grep -qx current "$logs/VCMI_Client_log.txt"
: > "$logs/VCMI_Client_log.txt"
bash "$launcher" "${args[@]}" > "$tmp/output"
[[ -e $logs/VCMI_Client_log.txt && $(ls -- "$logs/previous-logs" | wc -l) == 10 ]]
rm -rf -- "$logs/previous-logs" "$logs/VCMI_Client_log.txt"
mkdir -- "$profile/data/vcmi/Mods"
expect_fail "${args[@]}" --verify-only
rmdir -- "$profile/data/vcmi/Mods"
exercise_reporter_launches
mv -- "$profile/config" "$profile/config-real"
ln -s -- "$profile/config-real" "$profile/config"
expect_fail "${args[@]}" --verify-only
[[ ! -e $assets/Saves && ! -e $engine/Saves ]]
[[ -e $assets/Mods/unwanted && -e $engine/Mods/unwanted ]]
printf '%s\n' 'PASS: verify-only, rejected inputs, isolated stub launch, signal lifecycle/status, reuse, lock ordering, cleanup; no game executed.'
