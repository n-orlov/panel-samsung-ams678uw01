# Samsung AMS678UW01 panel driver (OnePlus 8 Pro)

A mainline Linux DRM panel driver for the built-in display of the OnePlus 8 Pro
(`oneplus,instantnoodlep`, SM8250): a Samsung **AMS678UW01** AMOLED with an
ANA6706 display driver IC, 1440x3168 at 60 Hz, DSI command mode on 4 lanes,
DSC 1.1 (10 bpc / 10 bpp, two 720x16 slices).

No mainline or postmarketOS driver existed for this panel. It runs on a
postmarketOS phone, with the panel and the USB-C DisplayPort output active at
the same time.

## Contents

| Path | What |
|------|------|
| `drivers/gpu/drm/panel/panel-samsung-ams678uw01.c` | The driver |
| `patches/0001-arm64-dts-qcom-instantnoodlep-mdss-dp-gpu.patch` | Device tree prerequisites: display clock controller, MDSS, DP controller on the USB-C port, FSA4480 mux, Adreno 650 |
| `patches/0002-arm64-dts-qcom-instantnoodlep-dsi-panel-and-ams678uw01-driver.patch` | DSI0 + PHY, the panel node, its power rails and TE pin, plus the driver with its Kconfig and Makefile entries |

The patches are against `arch/arm64/boot/dts/qcom/sm8250-oneplus-instantnoodlep.dts`
of the postmarketOS `linux-postmarketos-qcom-sm8250` kernel (7.2). Apply 0001,
then 0002. Build the driver with `CONFIG_DRM_PANEL_SAMSUNG_AMS678UW01=m` (a
module, so a probe failure cannot take the rest of the display pipeline down).
The panel alone needs only the MDSS and display clock parts of 0001.
DisplayPort alt mode also needs `CONFIG_TYPEC_DP_ALTMODE` and msm DP fixes,
which are not included here.

## How it works

- The power-on, init and power-off sequences are the WQHD+ 60 Hz timing
  (`timing@3`) of the OnePlus vendor device tree,
  `dsi-panel-oplus19811-samsung-1440-3168-dsc-cmd.dtsi`. Rails and GPIOs come
  from the vendor `kona-sde-display.dtsi`.
- The PPS is packed from the same `drm_dsc_config` the DSI host and DPU use,
  and is sent both as a standard PPS packet and through the vendor register
  (`0x9E`), so encoder and decoder always agree.
- Brightness uses DCS `0x51` with a 16-bit value from 0 to 2047, through the
  backlight class.
- Power rails:
  - vddio: L14A, 1.8 V.
  - vdd: L11C, 3.3 V.
  - avdd: 5.5 V from an external boost, enabled by TLMM 61.
  - vout: 1.28 V from L2C, gated by TLMM 8.
- Pins: TE on TLMM 66, reset on TLMM 75.

## Status

Working: the panel lights, shows a picture at 1440x3168 at 60 Hz, and brightness
works. It runs alongside a 2560x1080 at 60 Hz DisplayPort monitor.

Not done:

- **ESD recovery.** The vendor driver polls register `0x0A` and resets the
  panel; this driver does not.
- **Link rate.** The DSI link runs at about 978 Mbps, against the vendor
  825.6 Mbps. It works, and could be lowered.
- **Power rails.** The vout gate on TLMM 8 and the 1.28 V L2C setting are taken
  from the vendor device tree. They are confirmed only in that the panel works.
- **Testing.** Tested on one device only.

## Licence

GPL-2.0-only, see [LICENSE](LICENSE).
