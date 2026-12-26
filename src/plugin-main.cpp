#include <obs-module.h>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("studio-ai-filters", "en-US")

void register_ai_background_filter();
void register_studio_audio_filter();

MODULE_EXPORT const char *obs_module_name(void)
{
	return "Studio AI Filters";
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return "AI background blur/replacement for video and AI voice clean-up for audio, using ONNX Runtime";
}

bool obs_module_load(void)
{
	register_ai_background_filter();
	register_studio_audio_filter();
	blog(LOG_INFO, "[studio-ai-filters] loaded, version %s", PLUGIN_VERSION);
	return true;
}

void obs_module_post_load(void)
{
	// Up to 0.2.0 this module was called obs-ai-background. With both installed,
	// whichever loads first registers the filters and the other is ignored.
	if (obs_get_module("obs-ai-background"))
		blog(LOG_WARNING, "[studio-ai-filters] the old obs-ai-background plugin is also installed and may be "
				  "used instead of this version; close OBS and delete its folder");
}
