#include "frontier/runtime/engine.h"

#include <cmath>
#include <cstdio>

namespace frontier {

namespace {

class JsonObject {
public:
    void Text(std::string_view key, std::string_view value) {
        Key(key);
        out_.push_back('"');
        for (const char c : value) {
            const auto byte = static_cast<unsigned char>(c);
            if (c == '"' || c == '\\') {
                out_.push_back('\\');
                out_.push_back(c);
            } else if (byte < 0x20U) {
                char buffer[8];
                std::snprintf(buffer, sizeof buffer, "\\u%04x", static_cast<unsigned>(byte));
                out_.append(buffer);
            } else {
                out_.push_back(c);
            }
        }
        out_.push_back('"');
    }

    void Number(std::string_view key, double value) {
        Key(key);
        char buffer[40];
        std::snprintf(buffer, sizeof buffer, "%.4f", std::isfinite(value) ? value : 0.0);
        out_.append(buffer);
    }

    template <typename T>
        requires std::is_integral_v<T>
    void Integer(std::string_view key, T value) {
        Key(key);
        out_.append(std::to_string(value));
    }

    void Raw(std::string_view key, std::string_view json) {
        Key(key);
        out_.append(json);
    }

    [[nodiscard]] std::string Finish() { return out_ + "}"; }

private:
    void Key(std::string_view key) {
        if (out_.size() > 1) {
            out_.push_back(',');
        }
        out_.append("\"").append(key).append("\":");
    }

    std::string out_{"{"};
};

std::string PercentilesJson(const Percentiles& p) {
    JsonObject json;
    json.Number("p50", p.p50);
    json.Number("p95", p.p95);
    json.Number("p99", p.p99);
    return json.Finish();
}

} // namespace

std::string ToJson(const TelemetrySnapshot& s) {
    JsonObject memory;
    memory.Integer("heapBytes", s.platformMemory.reservedBytes);
    memory.Integer("heapLimitBytes", s.platformMemory.limitBytes);
    memory.Integer("engineBytes", s.engineMemory.bytesInUse);
    memory.Integer("engineHighWaterBytes", s.engineMemory.highWaterBytes);

    JsonObject camera;
    camera.Number("x", static_cast<double>(s.camera.position.x));
    camera.Number("y", static_cast<double>(s.camera.position.y));
    camera.Number("z", static_cast<double>(s.camera.position.z));
    camera.Number("yaw", static_cast<double>(s.camera.yaw));
    camera.Number("pitch", static_cast<double>(s.camera.pitch));

    JsonObject json;
    json.Text("state", ToString(s.state));
    json.Integer("frames", s.frames);
    json.Integer("fixedSteps", s.fixedSteps);
    json.Raw("frameMs", PercentilesJson(s.frameMs));
    json.Raw("cpuMs", PercentilesJson(s.cpuMs));
    json.Raw("gpuMs", s.gpuTiming ? PercentilesJson(s.gpuMs) : "null");
    json.Integer("drawCalls", s.render.drawCalls);
    json.Integer("triangles", s.render.triangles);
    json.Integer("width", s.surface.width);
    json.Integer("height", s.surface.height);
    json.Raw("memory", memory.Finish());
    json.Integer("workers", s.workers);
    json.Integer("jobs", s.jobs);
    json.Integer("gpuErrors", s.gpuErrors);
    json.Integer("deviceRecoveries", s.deviceRecoveries);
    json.Integer("inputEvents", s.inputEvents);
    json.Raw("camera", camera.Finish());
    json.Text("adapter", s.adapter);
    json.Text("lastError", s.lastError);
    return json.Finish();
}

} // namespace frontier
