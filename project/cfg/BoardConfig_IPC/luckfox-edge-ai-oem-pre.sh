#!/bin/bash
# Trim the packaged oem and rootfs directories to what an on-device camera +
# NPU application needs. Works by keep-lists, so new SDK demos stay out.

OEM=$RK_PROJECT_PACKAGE_OEM_DIR/usr
ROOTFS=$RK_PROJECT_PACKAGE_ROOTFS_DIR

if [ ! -d "$OEM" ] || [ ! -d "$ROOTFS" ]; then
	echo "edge-ai: package directories not found, nothing trimmed"
	exit 1
fi

# keep_only <dir> <name pattern>...
function keep_only() {
	local dir=$1 path name pattern keep
	shift
	for path in "$dir"/*; do
		name=$(basename "$path")
		keep=n
		for pattern in "$@"; do
			[[ $name == $pattern ]] && keep=y && break
		done
		[ $keep = y ] || rm -rf "$path"
	done
}

# rkipc stays as the camera preview until the application replaces it.
keep_only $OEM/bin traffic_sign rkipc RkLunch.sh RkLunch-stop.sh dumpsys simple_vi_get_frame_rkaiq

keep_only $OEM/lib \
	librknnmrt.so librga.so librve.so libivs.so librockiva.so \
	librockit.so librockchip_mpp.so* librkaiq.so \
	librkmuxer.so librksysutils.so libwpa_client.so \
	librkaudio.so librkaudio_common.so librkaudio_detect.so libaec_bf_process.so \
	libfreetype.so* libpng*.so* libiconv.so* libz.so*

keep_only $OEM/ko \
	insmod_ko.sh hpmcu_wrap.bin release_version.txt \
	mis5001.ko video_rkcif.ko video_rkisp.ko \
	phy-rockchip-csi2-dphy-hw.ko phy-rockchip-csi2-dphy.ko \
	rk_dvbm.ko rga3.ko mpp_vcodec.ko rknpu.ko rockit.ko rve.ko
sed -i '/insmod_wifi.sh/d' $OEM/ko/insmod_ko.sh

keep_only $OEM/share traffic_sign iqfiles rkipc-mis5001-300w.ini image.bmp simsun_en.ttf

# Preview: main stream only. No motion detection, JPEG, sub stream or OSD.
sed -i -E 's/^(enable_ivs|enable_jpeg|enable_venc_1|enable_osd) = 1/\1 = 0/' \
	$OEM/share/rkipc-mis5001-300w.ini

# busybox and the SDK rootfs template install these unconditionally
rm -f $ROOTFS/etc/init.d/S50telnet
