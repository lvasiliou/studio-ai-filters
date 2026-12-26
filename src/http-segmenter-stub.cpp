#include "segmenter.h"

#include <stdexcept>

// The HTTP engine is built on WinHTTP and WIC. Platforms without it link this
// instead, so a scene collection from Windows reports a clear error.
std::unique_ptr<Segmenter> createHttpSegmenter(const SegmenterConfig &)
{
	throw std::runtime_error("the HTTP engine is only available on Windows; choose the built-in engine");
}
