# This script will be called just before starting build process for BL602
# It allows you to make changes to the SDK, for example..
# For example, you can use changed files in the SDK for the automated build during the checks for a PR without changing the SDK itself:
# So your PR needs a modified define in the SDK, for example ? This script can make this change directly before the build.
#
#
# As an example you will find a script below which will copy all content of the "override"
# directory to the corresponding location in the SDK
#
#DIRNAME=$(dirname $0);
#echo "PREBUILD script! Executed from $DIRNAME!"
# allow whitespace in file or path, so take only newline as seperator
#OFS=$IFS
#IFS='
#'
#for X in $(find platforms/BL602/override/ -type f);do
#	# script is executed from main app directory, so take found file and path as source
#	S=${X};
#	# destination is path stripped from path to override
#	# so inside "override" we have the full path to the file
#	# starting with "sdk/OpenBL602/..."
#	D=${X#platforms/BL602/override/};
#	# if file is present, we replace it, otherwise file is added ...
#	[ -e $D ] && echo "PREBUILD: replacing file\n\t$D\n\twith file\n\t$S" || echo "PREBUILD: adding file\n\t$S\n\tas\n\t$D"
#	cp $S $D;
#done
## restore IFS to whatever it was before ...
#IFS=$OFS
# you can also use all other commands to change files, like
# sed -i "s/#define FOO bar/#define FOO baz/" sdk/OpenBL602/components/bl602/bl602_std/file_to_change.c
# or, let's assume you made a local change to your SDK
# and make a diff from that change (inside sdk/OpenBL602/)
# git diff > ../../platforms/BL602/my_change.diff
# ( or make the diff and copy this file to platforms/BL602)
#
# and then in pre_build.sh you apply this patch with:
#
# patch -p 1 -d sdk/OpenBL602 < platforms/BL602/my_change.diff

LWIP_MK="sdk/OpenBL602/components/network/lwip/bouffalo.mk"

if [ -f "$LWIP_MK" ]; then
	if grep -q 'src/apps/mdns' "$LWIP_MK"; then
		echo "PREBUILD BL602: lwIP mdns source already enabled"
	else
		echo "PREBUILD BL602: enabling lwIP mdns source"
		sed -i 's@src/apps/mqtt@src/apps/mqtt src/apps/mdns@' "$LWIP_MK"
	fi
else
	echo "PREBUILD BL602: WARN lwip component makefile not found: $LWIP_MK"
fi

# The SDK's Wi-Fi manager prints passphrases and PSKs to the UART console.
# Each file must end up with its expected number of masks;
# an SDK update that reshapes a print line fails the build instead of leaking again.
WIFI_MGMR="sdk/OpenBL602/components/network/wifi_manager/bl60x_wifi_driver"
MASK='"\*\*\*\*\*\*\*\*"'

mask_secret() {
	if grep -q "$2" "$WIFI_MGMR/$1"; then
		echo "PREBUILD BL602: masking a secret printed by $1"
		sed -i "s@$2@$3@" "$WIFI_MGMR/$1"
	fi
}

expect_masks() {
	found=$(grep -c "$MASK" "$WIFI_MGMR/$1")
	if [ "$found" != "$2" ]; then
		echo "PREBUILD BL602: ERROR $1 has $found of $2 secret masks; review its printf calls"
		exit 1
	fi
}

mask_secret wifi_mgmr.c ', profile_msg->passphr);' ', "********");'
mask_secret wifi_mgmr.c ', profile_msg->psk);' ', "********");'
mask_secret wifi_mgmr.c ', ap->psk);' ', "********");'
mask_secret wifi_mgmr_ext.c '^\( *\)wifi_mgmr_ind_stat->passphr,$' '\1"********",'
mask_secret wifi_mgmr_cli.c 'argv\[getopt_env.optind+1\], bssid_set_flag' '"********", bssid_set_flag'
expect_masks wifi_mgmr.c 3
expect_masks wifi_mgmr_ext.c 1
expect_masks wifi_mgmr_cli.c 1

# The SDK's 8 KB lwIP heap also holds every socket write's copy.
# Two overlapping HTTP replies exhaust it, and each blocked write then waits a whole poll interval (1 s).
# The heap is linked into ram_wifi: 14 KB leaves 288 bytes of it spare, 24 KB overflows it.
LWIPOPTS="sdk/OpenBL602/components/network/lwip/lwip-port/config/lwipopts.h"
if grep -q '^#define MEM_SIZE  *(8\*1024)$' "$LWIPOPTS"; then
	echo "PREBUILD BL602: raising the lwIP heap to 14 KB"
	sed -i 's@^#define MEM_SIZE  *(8\*1024)$@#define MEM_SIZE                (14*1024)@' "$LWIPOPTS"
fi
found=$(grep -c '^#define MEM_SIZE  *(14\*1024)$' "$LWIPOPTS")
if [ "$found" != 1 ] || grep -q '^#define MEM_SIZE  *(8\*1024)$' "$LWIPOPTS"; then
	echo "PREBUILD BL602: ERROR $LWIPOPTS has $found of 1 expected 14 KB MEM_SIZE define"
	exit 1
fi

# lwIP never accepts a connection from a port it still holds in TIME_WAIT, for up to 2 minutes.
# Linux can reuse a source port within seconds, and that client then waits until it times out.
LWIP_DIFF="platforms/BL602/lwip_reopen_time_wait.diff"
if git -C sdk/OpenBL602 apply --reverse --check - < "$LWIP_DIFF" 2>/dev/null; then
	echo "PREBUILD BL602: lwIP already reopens connections in TIME_WAIT"
elif git -C sdk/OpenBL602 apply - < "$LWIP_DIFF"; then
	echo "PREBUILD BL602: letting lwIP reopen connections in TIME_WAIT"
fi
# git apply exits 0 without changing anything when the SDK is a plain directory inside another repository.
if ! grep -q 'RFC 1122 4.2.2.13' sdk/OpenBL602/components/network/lwip/src/core/tcp_in.c; then
	echo "PREBUILD BL602: ERROR $LWIP_DIFF was not applied to the SDK"
	exit 1
fi

# The closed Wi-Fi library resets the radio when a data frame waits 200 ms to be sent, losing packets.
# With 2 s, 5 minutes of pings went from 134 resets and 4.1% lost to no resets and 0.3% lost,
# but took 68 ms on average instead of 46 ms, since a frame that waits now holds up the ones behind it.
# The limit is a constant in txl_payload_handle_backup and the first entry of TX_TIMEOUT, both in txl_cntrl.o.
# Management frames share the constant, so one entering an idle queue also gets 2 s.
WIFI_LIB="sdk/OpenBL602/components/network/wifi/lib/libwifi.a"
WIFI_LIB_200MS="5d28101ba35eef2a6350f2dc1136da54bbca5d92149c69250e224ca8a32eefc1"
WIFI_LIB_2S="597afd8a38a5ea71f64a93ab4bed3abb6041cf086d39d45650a7190fea627004"

sha256_of() {
	sha256sum "$1" | cut -d ' ' -f 1
}

poke() {
	printf "$3" | dd of="$1" bs=1 seek="$2" conv=notrunc 2>/dev/null
}

if ! command -v sha256sum >/dev/null; then
	echo "PREBUILD BL602: ERROR sha256sum is needed to check $WIFI_LIB"
	exit 1
fi
if [ "$(sha256_of "$WIFI_LIB")" = "$WIFI_LIB_200MS" ]; then
	echo "PREBUILD BL602: raising the Wi-Fi transmit limit to 2 s"
	cp "$WIFI_LIB" "$WIFI_LIB.new"
	poke "$WIFI_LIB.new" 1992906 '\267\213\036\000' # lui s7,0x1e8
	poke "$WIFI_LIB.new" 1992942 '\223\213\013\110' # addi s7,s7,1152
	poke "$WIFI_LIB.new" 1996328 '\200\204\036\000' # TX_TIMEOUT[0] = 2000000 us
	if [ "$(sha256_of "$WIFI_LIB.new")" != "$WIFI_LIB_2S" ]; then
		echo "PREBUILD BL602: ERROR patching a copy of $WIFI_LIB gave an unexpected result"
		exit 1
	fi
	mv "$WIFI_LIB.new" "$WIFI_LIB"
elif [ "$(sha256_of "$WIFI_LIB")" != "$WIFI_LIB_2S" ]; then
	echo "PREBUILD BL602: ERROR unknown $WIFI_LIB; if the SDK updated it, redo or drop this patch"
	exit 1
fi
