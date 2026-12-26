// Loads the staged plugin into real libobs, runs both filters and checks what
// comes out. Linux only; needs an X display (xvfb-run is enough).
//
//   obs-smoke-test <plugin folder> <portrait image> [speech.f32] [output prefix]
//
// The checks expect a face around 43 % across and 24 % down, and background in
// the top left corner (NASA portrait "astronaut.png" from scikit-image).
// speech.f32 is raw mono float audio at 48 kHz.

#include <obs-module.h>
#include <obs-nix-platform.h>
#include <graphics/vec4.h>
#include <util/platform.h>

#include <X11/Xlib.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char *what)
{
	printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
	if (!ok)
		failures++;
}

void logHandler(int level, const char *format, va_list args, void *)
{
	char text[4096];
	vsnprintf(text, sizeof text, format, args);
	if (level <= LOG_WARNING || strstr(text, "ai-"))
		printf("      [obs %d] %s\n", level, text);
}

bool loadModule(const std::string &binary, const std::string &data)
{
	obs_module_t *module = nullptr;
	return obs_open_module(&module, binary.c_str(), data.c_str()) == MODULE_SUCCESS && obs_init_module(module);
}

std::string statusOf(obs_source_t *filter)
{
	obs_properties_t *props = obs_source_properties(filter);
	const char *text = obs_property_description(obs_properties_get(props, "status"));
	std::string out = text ? text : "";
	obs_properties_destroy(props);
	return out;
}

struct Image {
	uint32_t w = 0, h = 0;
	std::vector<uint8_t> rgba;

	// Mean absolute difference to the right-hand neighbour: high for detail, low for blur.
	double detail(uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1) const
	{
		double sum = 0;
		size_t n = 0;
		for (uint32_t y = y0; y < y1; y++)
			for (uint32_t x = x0; x + 1 < x1; x++, n++)
				sum += std::abs(rgba[(y * w + x) * 4 + 1] - rgba[(y * w + x + 1) * 4 + 1]);
		return n ? sum / (double)n : 0;
	}

	double difference(const Image &o, uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1) const
	{
		double sum = 0;
		size_t n = 0;
		for (uint32_t y = y0; y < y1; y++)
			for (uint32_t x = x0; x < x1; x++)
				for (int c = 0; c < 3; c++, n++)
					sum += std::abs(rgba[(y * w + x) * 4 + c] - o.rgba[(y * w + x) * 4 + c]);
		return n ? sum / (double)n : 0;
	}

	void save(const std::string &path) const
	{
		if (FILE *f = fopen(path.c_str(), "wb")) {
			fprintf(f, "P6\n%u %u\n255\n", w, h);
			for (size_t i = 0; i < rgba.size(); i += 4)
				fwrite(&rgba[i], 1, 3, f);
			fclose(f);
		}
	}
};

Image render(obs_source_t *source)
{
	Image img;
	img.w = obs_source_get_width(source);
	img.h = obs_source_get_height(source);
	if (!img.w || !img.h)
		return img;
	img.rgba.resize((size_t)img.w * img.h * 4);

	obs_enter_graphics();
	gs_texrender_t *target = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
	gs_stagesurf_t *stage = gs_stagesurface_create(img.w, img.h, GS_RGBA);
	if (gs_texrender_begin(target, img.w, img.h)) {
		struct vec4 clear;
		vec4_zero(&clear);
		gs_clear(GS_CLEAR_COLOR, &clear, 0.0f, 0);
		gs_ortho(0.0f, (float)img.w, 0.0f, (float)img.h, -100.0f, 100.0f);
		gs_blend_state_push();
		gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
		obs_source_video_render(source);
		gs_blend_state_pop();
		gs_texrender_end(target);

		uint8_t *data;
		uint32_t stride;
		gs_stage_texture(stage, gs_texrender_get_texture(target));
		if (gs_stagesurface_map(stage, &data, &stride)) {
			for (uint32_t y = 0; y < img.h; y++)
				memcpy(&img.rgba[(size_t)y * img.w * 4], data + (size_t)y * stride, (size_t)img.w * 4);
			gs_stagesurface_unmap(stage);
		}
	}
	gs_stagesurface_destroy(stage);
	gs_texrender_destroy(target);
	obs_leave_graphics();
	return img;
}

void testVideo(const char *portrait, const std::string &prefix)
{
	obs_data_t *settings = obs_data_create();
	obs_data_set_string(settings, "file", portrait);
	obs_source_t *image = obs_source_create_private("image_source", "portrait", settings);
	obs_data_release(settings);
	obs_source_inc_showing(image);
	obs_source_inc_active(image);
	os_sleep_ms(500);

	const Image before = render(image);
	check(before.w > 0, "portrait loads");
	if (!before.w)
		return;

	settings = obs_data_create();
	obs_data_set_double(settings, "blur_amount", 20.0);
	obs_source_t *filter = obs_source_create_private("ai_background_filter", "blur", settings);
	obs_source_filter_add(image, filter);

	Image flat; // the replacement background
	flat.w = flat.h = 64;
	flat.rgba.assign(64 * 64 * 4, 0);
	for (size_t i = 2; i < flat.rgba.size(); i += 4)
		flat.rgba[i] = 255;
	const std::string backdrop = prefix + "backdrop.ppm";
	flat.save(backdrop);

	const char *names[] = {"blur", "image", "colour", "transparent"};
	const uint32_t w = before.w, h = before.h;
	for (int mode = 0; mode < 4; mode++) {
		obs_data_set_int(settings, "mode", mode);
		obs_data_set_int(settings, "bg_color", 0xFF00FF00);
		obs_data_set_string(settings, "bg_image", backdrop.c_str());
		obs_source_update(filter, settings);
		Image after;
		for (int i = 0; i < 60; i++) {
			after = render(image);
			os_sleep_ms(33);
		}
		after.save(prefix + names[mode] + ".ppm");

		const double person = after.difference(before, w * 39 / 100, h * 19 / 100, w * 47 / 100, h * 29 / 100);
		const double corner = after.difference(before, 0, 0, w / 8, h / 8);
		printf("      %s: face changed by %.2f, corner by %.2f\n", names[mode], person, corner);
		check(person < 3.0, (std::string(names[mode]) + ": person is left alone").c_str());
		if (mode == 0) {
			const double d0 = before.detail(0, 0, w / 8, h / 8), d1 = after.detail(0, 0, w / 8, h / 8);
			printf("      background detail %.2f -> %.2f\n", d0, d1);
			check(d1 < d0 * 0.6, "blur: background is blurred");
		} else {
			check(corner > 10.0, (std::string(names[mode]) + ": background is replaced").c_str());
		}
	}

	const std::string status = statusOf(filter);
	printf("      %s\n", status.c_str());
	check(status.rfind("Running", 0) == 0, "background filter reports it is running");

	obs_data_set_string(settings, "backend", "http");
	obs_source_update(filter, settings);
	os_sleep_ms(500);
	const std::string http = statusOf(filter);
	printf("      %s\n", http.c_str());
	check(http.find("only available on Windows") != std::string::npos, "web engine reports a clear error");

	obs_data_release(settings);
	obs_source_filter_remove(image, filter);
	obs_source_release(filter);
	obs_source_dec_active(image);
	obs_source_dec_showing(image);
	obs_source_release(image);
}

struct Capture {
	std::mutex mutex;
	std::vector<float> samples;
};

void onAudio(void *param, obs_source_t *, const struct audio_data *audio, bool)
{
	auto *c = static_cast<Capture *>(param);
	std::lock_guard<std::mutex> lock(c->mutex);
	const float *p = (const float *)audio->data[0];
	c->samples.insert(c->samples.end(), p, p + audio->frames);
}

double rmsDb(const std::vector<float> &v, size_t from, size_t to)
{
	double sum = 0;
	to = std::min(to, v.size());
	for (size_t i = from; i < to; i++)
		sum += (double)v[i] * v[i];
	return to > from ? 10.0 * std::log10(sum / (double)(to - from) + 1e-12) : 0.0;
}

void testAudio(const std::vector<float> &speech, const std::string &prefix)
{
	struct obs_source_info info = {};
	info.id = "smoke_test_mic";
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_AUDIO;
	info.get_name = [](void *) { return "mic"; };
	info.create = [](obs_data_t *, obs_source_t *s) -> void * { return s; };
	info.destroy = [](void *) {};
	obs_register_source(&info);

	obs_source_t *mic = obs_source_create_private("smoke_test_mic", "mic", nullptr);
	obs_data_t *settings = obs_data_create();
	obs_data_set_bool(settings, "auto_level", false);
	obs_source_t *filter = obs_source_create_private("ai_studio_audio_filter", "studio", settings);
	obs_data_release(settings);
	obs_source_filter_add(mic, filter);

	Capture capture;
	obs_source_add_audio_capture_callback(mic, onAudio, &capture);

	// Two seconds of noise alone, then the speech with the same noise under it.
	const size_t rate = 48000, lead = 2 * rate, block = 480;
	std::vector<float> input(lead + speech.size());
	uint32_t seed = 1;
	for (size_t i = 0; i < input.size(); i++) {
		seed = seed * 1664525u + 1013904223u;
		input[i] = ((float)(seed >> 8) / 8388608.0f - 1.0f) * 0.03f + (i >= lead ? speech[i - lead] : 0.0f);
	}

	const uint64_t start = os_gettime_ns();
	for (size_t i = 0; i + block <= input.size(); i += block) {
		struct obs_source_audio audio = {};
		audio.data[0] = (const uint8_t *)&input[i];
		audio.frames = block;
		audio.speakers = SPEAKERS_MONO;
		audio.format = AUDIO_FORMAT_FLOAT_PLANAR;
		audio.samples_per_sec = rate;
		audio.timestamp = start + (uint64_t)i * 1000000000ull / rate;
		obs_source_output_audio(mic, &audio);
		os_sleepto_ns(audio.timestamp + (uint64_t)block * 1000000000ull / rate);
	}
	const std::string status = statusOf(filter);
	obs_source_remove_audio_capture_callback(mic, onAudio, &capture);

	const std::vector<float> &out = capture.samples;
	const double noiseIn = rmsDb(input, rate, lead), noiseOut = rmsDb(out, rate, lead - rate / 4);
	printf("      noise alone: %.1f dB -> %.1f dB\n", noiseIn, noiseOut);
	check(out.size() > input.size() * 9 / 10, "audio comes out of the filter");
	check(noiseOut < noiseIn - 20.0, "studio filter removes noise");
	if (!speech.empty()) {
		const double speechIn = rmsDb(input, lead, input.size()), speechOut = rmsDb(out, lead, out.size());
		printf("      speech: %.1f dB -> %.1f dB\n", speechIn, speechOut);
		check(std::abs(speechOut - speechIn) < 10.0, "studio filter keeps speech");
	}
	printf("      %s\n", status.c_str());
	if (FILE *f = fopen((prefix + "audio.f32").c_str(), "wb")) {
		fwrite(out.data(), sizeof(float), out.size(), f);
		fclose(f);
	}

	obs_source_filter_remove(mic, filter);
	obs_source_release(filter);
	obs_source_release(mic);
}

} // namespace

int main(int argc, char **argv)
{
	setvbuf(stdout, nullptr, _IOLBF, 0);
	if (argc < 3) {
		fprintf(stderr, "usage: %s <plugin folder> <portrait> [speech.f32] [output prefix]\n", argv[0]);
		return 2;
	}
	const std::string plugin = argv[1], prefix = argc > 4 ? argv[4] : "smoke-";

	std::vector<float> speech;
	if (argc > 3) {
		if (FILE *f = fopen(argv[3], "rb")) {
			float buf[4096];
			for (size_t n; (n = fread(buf, sizeof(float), 4096, f)) > 0;)
				speech.insert(speech.end(), buf, buf + n);
			fclose(f);
		}
	}

	base_set_log_handler(logHandler, nullptr);
	Display *display = XOpenDisplay(nullptr);
	if (!display) {
		fprintf(stderr, "no X display\n");
		return 2;
	}
	obs_set_nix_platform(OBS_NIX_PLATFORM_X11_EGL);
	obs_set_nix_platform_display(display);

	if (!obs_startup("en-US", nullptr, nullptr))
		return 2;
	printf("libobs %s\n", obs_get_version_string());

	struct obs_video_info ovi = {};
	ovi.graphics_module = "libobs-opengl";
	ovi.fps_num = 30;
	ovi.fps_den = 1;
	ovi.base_width = ovi.output_width = 640;
	ovi.base_height = ovi.output_height = 480;
	ovi.output_format = VIDEO_FORMAT_NV12;
	ovi.colorspace = VIDEO_CS_709;
	ovi.range = VIDEO_RANGE_PARTIAL;
	if (obs_reset_video(&ovi) != OBS_VIDEO_SUCCESS) {
		fprintf(stderr, "could not start video\n");
		return 2;
	}
	struct obs_audio_info oai = {48000, SPEAKERS_MONO};
	obs_reset_audio(&oai);

	check(loadModule(OBS_PLUGIN_DIR "/image-source.so", OBS_PLUGIN_DATA_DIR "/image-source"), "OBS image source loads");
	check(loadModule(plugin + "/bin/64bit/studio-ai-filters.so", plugin + "/data"), "plugin loads");
	obs_post_load_modules();

	testVideo(argv[2], prefix);
	testAudio(speech, prefix);

	obs_shutdown();
	check(bnum_allocs() == 0, "no OBS memory leaked");
	XCloseDisplay(display);
	printf("%s\n", failures ? "FAILED" : "ALL PASSED");
	return failures ? 1 : 0;
}
