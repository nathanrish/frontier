#include "frontier/core/json.h"
#include "frontier/runtime/engine.h"

namespace frontier {

namespace {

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
    json.Integer("instances", s.render.instances);
    json.Integer("culled", s.render.culled);
    json.Text("quality", ToString(s.quality));
    json.Number("renderScale", static_cast<double>(s.renderScale));
    json.Integer("width", s.surface.width);
    json.Integer("height", s.surface.height);
    json.Raw("memory", memory.Finish());
    json.Integer("gpuBytes", s.gpuBytes);
    json.Integer("workers", s.workers);
    json.Integer("jobs", s.jobs);
    json.Integer("gpuErrors", s.gpuErrors);
    json.Integer("deviceRecoveries", s.deviceRecoveries);
    json.Integer("pipelines", s.pipelines);
    json.Integer("pipelinesPending", s.pipelinesPending);
    json.Integer("inputEvents", s.inputEvents);
    json.Raw("camera", camera.Finish());
    json.Text("adapter", s.adapter);
    json.Text("lastError", s.lastError);
    json.Raw("game", s.game);
    return json.Finish();
}

} // namespace frontier
