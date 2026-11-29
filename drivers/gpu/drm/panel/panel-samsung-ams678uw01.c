// SPDX-License-Identifier: GPL-2.0-only
/*
 * Samsung AMS678UW01 (ANA6706 DDIC) 1440x3168 AMOLED, DSC 1.1 command mode.
 * Fitted to the OnePlus 8 Pro (oneplus,instantnoodlep).
 *
 * The init sequence is the WQHD+ 60 Hz timing of the OnePlus sm8250 vendor
 * device tree (dsi-panel-oplus19811-samsung-1440-3168-dsc-cmd.dtsi, timing@3).
 * The vendor PPS (DCS 0x9E) is replaced by the PPS packed from the DSC config
 * the DSI host and DPU are programmed with, sent both as a standard PPS packet
 * and through the vendor register, so encoder and decoder always agree.
 */

#include <linux/backlight.h>
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/regulator/consumer.h>

#include <drm/display/drm_dsc.h>
#include <drm/display/drm_dsc_helper.h>
#include <drm/drm_mipi_dsi.h>
#include <drm/drm_modes.h>
#include <drm/drm_panel.h>
#include <drm/drm_probe_helper.h>

#include <video/mipi_display.h>

#define AMS678UW01_VENDOR_PPS_REG	0x9e
#define AMS678UW01_VENDOR_PPS_LEN	88

struct ams678uw01 {
	struct drm_panel panel;
	struct mipi_dsi_device *dsi;
	struct drm_dsc_config dsc;
	struct gpio_desc *reset_gpio;
	struct regulator_bulk_data supplies[4];
};

static inline struct ams678uw01 *to_ams678uw01(struct drm_panel *panel)
{
	return container_of(panel, struct ams678uw01, panel);
}

/* Samsung level-2 test key */
#define ams678uw01_key_on(ctx) \
	mipi_dsi_dcs_write_seq_multi(ctx, 0xf0, 0x5a, 0x5a)
#define ams678uw01_key_off(ctx) \
	mipi_dsi_dcs_write_seq_multi(ctx, 0xf0, 0xa5, 0xa5)

static void ams678uw01_reset(struct ams678uw01 *ctx)
{
	/* vendor reset-sequence: high 10 ms, low 2 ms, high 10 ms */
	gpiod_set_value_cansleep(ctx->reset_gpio, 0);
	usleep_range(10000, 11000);
	gpiod_set_value_cansleep(ctx->reset_gpio, 1);
	usleep_range(2000, 3000);
	gpiod_set_value_cansleep(ctx->reset_gpio, 0);
	usleep_range(10000, 11000);
}

static int ams678uw01_on(struct ams678uw01 *ctx)
{
	struct mipi_dsi_device *dsi = ctx->dsi;
	struct mipi_dsi_multi_context dsi_ctx = { .dsi = dsi };
	struct drm_dsc_picture_parameter_set pps;
	u8 vendor_pps[1 + AMS678UW01_VENDOR_PPS_LEN];

	dsi->mode_flags |= MIPI_DSI_MODE_LPM;

	drm_dsc_pps_payload_pack(&pps, &ctx->dsc);
	vendor_pps[0] = AMS678UW01_VENDOR_PPS_REG;
	memcpy(&vendor_pps[1], &pps, AMS678UW01_VENDOR_PPS_LEN);

	mipi_dsi_dcs_exit_sleep_mode_multi(&dsi_ctx);
	mipi_dsi_msleep(&dsi_ctx, 11);

	ams678uw01_key_on(&dsi_ctx);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb0, 0x09);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb5, 0x08);
	ams678uw01_key_off(&dsi_ctx);

	ams678uw01_key_on(&dsi_ctx);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb0, 0x22);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf5, 0x65);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb0, 0x38);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf5, 0x0f);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb0, 0x56);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf5, 0xc4);
	ams678uw01_key_off(&dsi_ctx);

	ams678uw01_key_on(&dsi_ctx);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb0, 0x03);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xcb, 0xff, 0xff);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf7, 0x0f);
	ams678uw01_key_off(&dsi_ctx);
	mipi_dsi_msleep(&dsi_ctx, 11);

	/* DSC: compression on, PPS (standard packet and vendor register) */
	ams678uw01_key_on(&dsi_ctx);
	mipi_dsi_compression_mode_ext_multi(&dsi_ctx, true,
					    MIPI_DSI_COMPRESSION_DSC, 0);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xba, 0x03);
	mipi_dsi_picture_parameter_set_multi(&dsi_ctx, &pps);
	mipi_dsi_dcs_write_buffer_multi(&dsi_ctx, vendor_pps, sizeof(vendor_pps));
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf7, 0x0f);
	ams678uw01_key_off(&dsi_ctx);

	mipi_dsi_dcs_set_tear_on_multi(&dsi_ctx, MIPI_DSI_DCS_TEAR_MODE_VBLANK);
	mipi_dsi_dcs_set_column_address_multi(&dsi_ctx, 0, 1440 - 1);
	mipi_dsi_dcs_set_page_address_multi(&dsi_ctx, 0, 3168 - 1);

	ams678uw01_key_on(&dsi_ctx);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb0, 0x05);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb9, 0x07, 0x02, 0x40, 0x23);
	ams678uw01_key_off(&dsi_ctx);

	ams678uw01_key_on(&dsi_ctx);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb0, 0x0a);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xfb, 0x00);
	ams678uw01_key_off(&dsi_ctx);

	ams678uw01_key_on(&dsi_ctx);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb0, 0x54);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb5, 0x48);
	ams678uw01_key_off(&dsi_ctx);

	ams678uw01_key_on(&dsi_ctx);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x99, 0x40);
	ams678uw01_key_off(&dsi_ctx);

	ams678uw01_key_on(&dsi_ctx);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb0, 0x5c);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb1, 0x03);
	ams678uw01_key_off(&dsi_ctx);
	mipi_dsi_msleep(&dsi_ctx, 111);

	ams678uw01_key_on(&dsi_ctx);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb0, 0x0b);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb1, 0x01);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb0, 0x02);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xb5, 0x13);
	/* normal mode, smooth dimming on */
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, MIPI_DCS_WRITE_CONTROL_DISPLAY, 0x28);
	ams678uw01_key_off(&dsi_ctx);

	/* 60 Hz */
	ams678uw01_key_on(&dsi_ctx);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0x60, 0x00);
	mipi_dsi_dcs_write_seq_multi(&dsi_ctx, 0xf7, 0x0f);
	ams678uw01_key_off(&dsi_ctx);

	mipi_dsi_dcs_set_display_on_multi(&dsi_ctx);

	return dsi_ctx.accum_err;
}

static int ams678uw01_off(struct ams678uw01 *ctx)
{
	struct mipi_dsi_device *dsi = ctx->dsi;
	struct mipi_dsi_multi_context dsi_ctx = { .dsi = dsi };

	dsi->mode_flags &= ~MIPI_DSI_MODE_LPM;

	mipi_dsi_dcs_set_display_off_multi(&dsi_ctx);
	mipi_dsi_msleep(&dsi_ctx, 10);
	mipi_dsi_dcs_enter_sleep_mode_multi(&dsi_ctx);
	mipi_dsi_msleep(&dsi_ctx, 120);

	return dsi_ctx.accum_err;
}

static int ams678uw01_prepare(struct drm_panel *panel)
{
	struct ams678uw01 *ctx = to_ams678uw01(panel);
	struct device *dev = &ctx->dsi->dev;
	int ret;

	ret = regulator_bulk_enable(ARRAY_SIZE(ctx->supplies), ctx->supplies);
	if (ret < 0) {
		dev_err(dev, "Failed to enable regulators: %d\n", ret);
		return ret;
	}
	usleep_range(5000, 6000);

	ams678uw01_reset(ctx);

	ret = ams678uw01_on(ctx);
	if (ret < 0) {
		dev_err(dev, "Failed to initialize panel: %d\n", ret);
		gpiod_set_value_cansleep(ctx->reset_gpio, 1);
		regulator_bulk_disable(ARRAY_SIZE(ctx->supplies), ctx->supplies);
		return ret;
	}

	return 0;
}

static int ams678uw01_unprepare(struct drm_panel *panel)
{
	struct ams678uw01 *ctx = to_ams678uw01(panel);

	gpiod_set_value_cansleep(ctx->reset_gpio, 1);
	regulator_bulk_disable(ARRAY_SIZE(ctx->supplies), ctx->supplies);

	return 0;
}

static int ams678uw01_disable(struct drm_panel *panel)
{
	struct ams678uw01 *ctx = to_ams678uw01(panel);
	int ret;

	ret = ams678uw01_off(ctx);
	if (ret < 0)
		dev_err(&ctx->dsi->dev, "Failed to un-initialize panel: %d\n", ret);

	return 0;
}

static const struct drm_display_mode ams678uw01_mode = {
	.clock = (1440 + 80 + 8 + 80) * (3168 + 180 + 12 + 180) * 60 / 1000,
	.hdisplay = 1440,
	.hsync_start = 1440 + 80,
	.hsync_end = 1440 + 80 + 8,
	.htotal = 1440 + 80 + 8 + 80,
	.vdisplay = 3168,
	.vsync_start = 3168 + 180,
	.vsync_end = 3168 + 180 + 12,
	.vtotal = 3168 + 180 + 12 + 180,
	.width_mm = 71,
	.height_mm = 157,
	.type = DRM_MODE_TYPE_DRIVER | DRM_MODE_TYPE_PREFERRED,
};

static int ams678uw01_get_modes(struct drm_panel *panel,
				struct drm_connector *connector)
{
	return drm_connector_helper_get_modes_fixed(connector, &ams678uw01_mode);
}

static const struct drm_panel_funcs ams678uw01_panel_funcs = {
	.prepare = ams678uw01_prepare,
	.unprepare = ams678uw01_unprepare,
	.disable = ams678uw01_disable,
	.get_modes = ams678uw01_get_modes,
};

static int ams678uw01_bl_update_status(struct backlight_device *bl)
{
	struct mipi_dsi_device *dsi = bl_get_data(bl);
	u16 brightness = backlight_get_brightness(bl);

	/* 11-bit brightness, high byte first (vendor bl-high2bit) */
	return mipi_dsi_dcs_set_display_brightness_large(dsi, brightness);
}

static const struct backlight_ops ams678uw01_bl_ops = {
	.update_status = ams678uw01_bl_update_status,
};

static struct backlight_device *
ams678uw01_create_backlight(struct mipi_dsi_device *dsi)
{
	struct device *dev = &dsi->dev;
	const struct backlight_properties props = {
		.type = BACKLIGHT_RAW,
		.brightness = 300,
		.max_brightness = 2047,
	};

	return devm_backlight_device_register(dev, dev_name(dev), dev, dsi,
					      &ams678uw01_bl_ops, &props);
}

static int ams678uw01_probe(struct mipi_dsi_device *dsi)
{
	struct device *dev = &dsi->dev;
	struct ams678uw01 *ctx;
	int ret;

	ctx = devm_drm_panel_alloc(dev, struct ams678uw01, panel,
				   &ams678uw01_panel_funcs,
				   DRM_MODE_CONNECTOR_DSI);
	if (IS_ERR(ctx))
		return PTR_ERR(ctx);

	ctx->supplies[0].supply = "vddio";
	ctx->supplies[1].supply = "vout";
	ctx->supplies[2].supply = "vdd";
	ctx->supplies[3].supply = "avdd";
	ret = devm_regulator_bulk_get(dev, ARRAY_SIZE(ctx->supplies),
				      ctx->supplies);
	if (ret < 0)
		return dev_err_probe(dev, ret, "Failed to get regulators\n");

	/* held in reset until prepare */
	ctx->reset_gpio = devm_gpiod_get(dev, "reset", GPIOD_OUT_HIGH);
	if (IS_ERR(ctx->reset_gpio))
		return dev_err_probe(dev, PTR_ERR(ctx->reset_gpio),
				     "Failed to get reset-gpios\n");

	ctx->dsi = dsi;
	mipi_dsi_set_drvdata(dsi, ctx);

	dsi->lanes = 4;
	dsi->format = MIPI_DSI_FMT_RGB888;
	dsi->mode_flags = MIPI_DSI_MODE_LPM | MIPI_DSI_CLOCK_NON_CONTINUOUS;

	ctx->panel.prepare_prev_first = true;

	ctx->panel.backlight = ams678uw01_create_backlight(dsi);
	if (IS_ERR(ctx->panel.backlight))
		return dev_err_probe(dev, PTR_ERR(ctx->panel.backlight),
				     "Failed to create backlight\n");

	/* This panel only supports DSC (vendor: 10 bpc, 10 bpp, 2 x 720x16 slices) */
	dsi->dsc = &ctx->dsc;
	dsi->dsc_slice_per_pkt = 2;

	ctx->dsc.dsc_version_major = 1;
	ctx->dsc.dsc_version_minor = 1;
	ctx->dsc.slice_height = 16;
	ctx->dsc.slice_width = 720;
	ctx->dsc.slice_count = 1440 / 720;
	ctx->dsc.bits_per_component = 10;
	ctx->dsc.bits_per_pixel = 10 << 4; /* 4 fractional bits */
	ctx->dsc.block_pred_enable = true;

	drm_panel_add(&ctx->panel);

	ret = devm_mipi_dsi_attach(dev, dsi);
	if (ret < 0) {
		drm_panel_remove(&ctx->panel);
		return dev_err_probe(dev, ret, "Failed to attach to DSI host\n");
	}

	return 0;
}

static void ams678uw01_remove(struct mipi_dsi_device *dsi)
{
	struct ams678uw01 *ctx = mipi_dsi_get_drvdata(dsi);

	drm_panel_remove(&ctx->panel);
}

static const struct of_device_id ams678uw01_of_match[] = {
	{ .compatible = "samsung,ams678uw01" },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, ams678uw01_of_match);

static struct mipi_dsi_driver ams678uw01_driver = {
	.probe = ams678uw01_probe,
	.remove = ams678uw01_remove,
	.driver = {
		.name = "panel-samsung-ams678uw01",
		.of_match_table = ams678uw01_of_match,
	},
};
module_mipi_dsi_driver(ams678uw01_driver);

MODULE_DESCRIPTION("DRM driver for the Samsung AMS678UW01 (ANA6706) DSC command-mode AMOLED panel");
MODULE_LICENSE("GPL");
