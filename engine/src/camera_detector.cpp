#include "vtuber_core.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <linux/videodev2.h>
#include <string>
#include <sys/ioctl.h>
#include <unistd.h>
#include <vector>

namespace fs = std::filesystem;

namespace {

bool contains_case_insensitive(const std::string& haystack, const std::string& needle) {
    auto it = std::search(
        haystack.begin(), haystack.end(),
        needle.begin(), needle.end(),
        [](unsigned char ch1, unsigned char ch2) {
            return std::tolower(ch1) == std::tolower(ch2);
        }
    );
    return it != haystack.end();
}

int extract_video_index(const std::string& filename) {
    if (filename.rfind("video", 0) != 0) return -1;
    try {
        return std::stoi(filename.substr(5));
    } catch (...) {
        return -1;
    }
}

bool query_v4l2_device(const std::string& dev_path, int index, CameraInfo& info) {
    int fd = open(dev_path.c_str(), O_RDWR | O_NONBLOCK);
    if (fd < 0) return false;

    v4l2_capability cap{};
    bool valid = false;

    if (ioctl(fd, VIDIOC_QUERYCAP, &cap) == 0) {
        uint32_t caps = (cap.capabilities & V4L2_CAP_DEVICE_CAPS)
                            ? cap.device_caps
                            : cap.capabilities;

        if (caps & V4L2_CAP_VIDEO_CAPTURE) {
            std::string card_name(reinterpret_cast<const char*>(cap.card));
            info.index = index;
            std::snprintf(info.path, sizeof(info.path), "%s", dev_path.c_str());
            std::snprintf(info.name, sizeof(info.name), "%s", card_name.c_str());
            info.is_droidcam = contains_case_insensitive(card_name, "droidcam") ? 1 : 0;
            valid = true;
        }
    }

    close(fd);
    return valid;
}

} // namespace

extern "C" {

int list_video_devices(CameraInfo* out_cameras, int max_count) {
    if (!out_cameras || max_count <= 0) return 0;

    std::vector<std::pair<int, std::string>> candidates;
    std::error_code ec;

    for (const auto& entry : fs::directory_iterator("/dev", ec)) {
        if (ec) break;
        std::string fname = entry.path().filename().string();
        int idx = extract_video_index(fname);
        if (idx >= 0) {
            candidates.emplace_back(idx, entry.path().string());
        }
    }

    std::sort(candidates.begin(), candidates.end());

    int count = 0;
    for (const auto& [idx, path] : candidates) {
        if (count >= max_count) break;
        CameraInfo info{};
        if (query_v4l2_device(path, idx, info)) {
            out_cameras[count++] = info;
        }
    }

    return count;
}

int find_droidcam_index() {
    CameraInfo cameras[32];
    int total = list_video_devices(cameras, 32);
    for (int i = 0; i < total; ++i) {
        if (cameras[i].is_droidcam) {
            return cameras[i].index;
        }
    }
    return -1;
}

} // extern "C"
