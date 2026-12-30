#pragma once

#include <string>

namespace skynox {

// Captures the current default framebuffer with glReadPixels and encodes it to PNG on a worker
// thread (zlib). Files are written to <picturesDir>/<prefix>_<date>_<time>.png.
class ScreenshotCapture {
public:
    static void setOutputDir(const std::string& dir);
    static const std::string& outputDir();

    // GL thread. Reads the currently bound READ framebuffer (call with the default framebuffer
    // bound). Returns false when there is nothing to capture.
    static bool captureDefaultFramebuffer(int width, int height, int yFlipTop, const std::string& prefix);

    // Last saved path (empty until the first screenshot finished).
    static std::string lastSavedPath();
    // Number of screenshots saved this session.
    static int savedCount();
    // Blocks until pending worker threads finished (used by shutdown / tests).
    static void waitPending();
};

} // namespace skynox
