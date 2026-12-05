#include <SDL3/SDL.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
constexpr unsigned vertexStride = 5 * 4 * sizeof(float);
using Bytes = std::vector<unsigned char>;
using Clock = std::chrono::steady_clock;
double elapsed(Clock::time_point t) {
  return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
}
void verify(bool ok, const char *call) {
  if (!ok)
    throw std::runtime_error(std::string(call) + " " + SDL_GetError());
}
Bytes read(const std::string &path) {
  size_t n;
  auto p = (unsigned char *)SDL_LoadFile(path.c_str(), &n);
  verify(p != nullptr, path.c_str());
  Bytes b(p, p + n);
  SDL_free(p);
  return b;
}
SDL_GPUDevice *dev;
SDL_GPUBuffer *upload(const Bytes &data, SDL_GPUBufferUsageFlags usage) {
  SDL_GPUBufferCreateInfo bi = {usage, (Uint32)data.size()};
  auto b = SDL_CreateGPUBuffer(dev, &bi);
  verify(b, "buffer");
  SDL_GPUTransferBufferCreateInfo ti = {SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
                                        bi.size};
  auto t = SDL_CreateGPUTransferBuffer(dev, &ti);
  verify(t, "transfer");
  void *p = SDL_MapGPUTransferBuffer(dev, t, false);
  verify(p, "map");
  memcpy(p, data.data(), bi.size);
  SDL_UnmapGPUTransferBuffer(dev, t);
  auto cmd = SDL_AcquireGPUCommandBuffer(dev);
  auto pass = SDL_BeginGPUCopyPass(cmd);
  SDL_GPUTransferBufferLocation from = {t};
  SDL_GPUBufferRegion to = {b, 0, bi.size};
  SDL_UploadToGPUBuffer(pass, &from, &to, false);
  SDL_EndGPUCopyPass(pass);
  verify(SDL_SubmitGPUCommandBuffer(cmd), "upload");
  SDL_ReleaseGPUTransferBuffer(dev, t);
  return b;
}
SDL_GPUTexture *target(int w, int h, SDL_GPUTextureFormat format,
                       SDL_GPUTextureUsageFlags usage) {
  SDL_GPUTextureCreateInfo i = {};
  i.type = SDL_GPU_TEXTURETYPE_2D;
  i.format = format;
  i.usage = usage;
  i.width = w;
  i.height = h;
  i.layer_count_or_depth = 1;
  i.num_levels = 1;
  auto t = SDL_CreateGPUTexture(dev, &i);
  verify(t, "target");
  return t;
}
SDL_GPUShader *shader(bool frag, const std::string &base) {
  auto s = read(base + (frag ? "ps.spv" : "vs.spv"));
  SDL_GPUShaderCreateInfo i = {};
  i.code = s.data();
  i.code_size = s.size();
  i.format = SDL_GPU_SHADERFORMAT_SPIRV;
  i.entrypoint = frag ? "ps" : "vs";
  i.stage = frag ? SDL_GPU_SHADERSTAGE_FRAGMENT : SDL_GPU_SHADERSTAGE_VERTEX;
  i.num_storage_buffers = frag ? 3 : 0;
  i.num_uniform_buffers = 1;
  auto obj = SDL_CreateGPUShader(dev, &i);
  verify(obj, "shader");
  return obj;
}
int main(int argc, char **argv) try {
  if (argc != 5 && argc != 6) {
    puts("replay scene shader-directory width height [low-power]");
    return 2;
  }
  const std::string scene = std::string(argv[1]) + "/",
                    sh = std::string(argv[2]) + "/";
  const int w = atoi(argv[3]), h = atoi(argv[4]);
  verify(w > 0 && h > 0 && w <= 4096 && h <= 4096, "target extent");
  SDL_SetLogOutputFunction(
      [](void *, int, SDL_LogPriority, const char *message) {
        fprintf(stderr, "%s\n", message);
      },
      nullptr);
  verify(SDL_Init(SDL_INIT_VIDEO), "init");
  auto props = SDL_CreateProperties();
  SDL_SetStringProperty(props, SDL_PROP_GPU_DEVICE_CREATE_NAME_STRING,
                        "vulkan");
  SDL_SetBooleanProperty(
      props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN, true);
  bool lowPower = argc == 6;
  if (lowPower && strcmp(argv[5], "low-power") != 0)
    throw std::runtime_error("unknown device preference");
  SDL_SetBooleanProperty(
      props, SDL_PROP_GPU_DEVICE_CREATE_PREFERLOWPOWER_BOOLEAN, lowPower);
  SDL_SetLogPriority(SDL_LOG_CATEGORY_GPU, SDL_LOG_PRIORITY_INFO);
  dev = SDL_CreateGPUDeviceWithProperties(props);
  SDL_DestroyProperties(props);
  verify(dev, "device");
  auto color = target(w, h, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
                      SDL_GPU_TEXTUREUSAGE_COLOR_TARGET);
  auto depth = target(w, h, SDL_GPU_TEXTUREFORMAT_D32_FLOAT,
                      SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET);
  auto vs = shader(false, sh), ps = shader(true, sh);
  SDL_GPUColorTargetDescription cd = {};
  cd.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
  SDL_GPUGraphicsPipelineCreateInfo pi = {};
  pi.vertex_shader = vs;
  pi.fragment_shader = ps;
  SDL_GPUVertexBufferDescription desc = {0, vertexStride,
                                         SDL_GPU_VERTEXINPUTRATE_VERTEX};
  SDL_GPUVertexAttribute attr[5];
  for (Uint32 i = 0; i < 5; i++)
    attr[i] = {i, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, i * 16};
  pi.vertex_input_state = {&desc, 1, attr, 5};
  pi.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
  pi.target_info = {&cd, 1, SDL_GPU_TEXTUREFORMAT_D32_FLOAT, true};
  pi.depth_stencil_state.enable_depth_test = true;
  pi.depth_stencil_state.enable_depth_write = true;
  pi.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
  auto pipeline = SDL_CreateGPUGraphicsPipeline(dev, &pi);
  verify(pipeline, "pipeline");
  auto start = Clock::now();
  SDL_GPUBuffer *vb[2];
  Uint32 count[2];
  int j = 0;
  for (auto name : {"refined", "base"}) {
    auto data = read(scene + name);
    verify(!data.empty() && data.size() % (3 * vertexStride) == 0 &&
               data.size() <= UINT32_MAX,
           "triangle stream");
    count[j] = Uint32(data.size() / vertexStride);
    vb[j++] = upload(data, SDL_GPU_BUFFERUSAGE_VERTEX);
  }
  auto nodes = read(scene + "nodes");
  SDL_GPUBuffer *storage[] = {
      upload(nodes, SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ),
      upload(read(scene + "tris"), SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ),
      upload(read(scene + "atlas"), SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ)};
  verify(SDL_WaitForGPUIdle(dev), "idle");
  printf("Setup %.2f ms, %u/%u triangles\n", elapsed(start), count[0] / 3,
         count[1] / 3);
  struct Frame {
    float lamps[40];
    Uint32 mode, nodes, shadows, textured;
  } frame = {};
  struct Camera {
    float rows[16];
    Uint32 projectFromWorld;
    Uint32 padding[3];
  } camera = {};
  auto matrix = read(scene + "camera");
  verify(matrix.size() == sizeof camera.rows, "camera matrix");
  memcpy(camera.rows, matrix.data(), sizeof camera.rows);
  auto lamps = read(scene + "lamps");
  verify(lamps.size() == 160, "lamps");
  memcpy(frame.lamps, lamps.data(), 160);
  frame.nodes = Uint32(nodes.size() / 48);
  std::string prefix = scene + std::to_string(w) + (lowPower ? "-igpu-" : "-");
  FILE *stats = fopen((prefix + "times.csv").c_str(), "w");
  verify(stats, "csv");
  fprintf(stats, "iteration,mode,submit_ms,fenced_ms\n");
  SDL_GPUTransferBufferCreateInfo ti = {SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD,
                                        Uint32(w * h * 4)};
  auto transfer = SDL_CreateGPUTransferBuffer(dev, &ti);
  verify(transfer, "download");
  for (int it = -8; it < 53; ++it)
    for (int order = 0; order < 2; ++order) {
      unsigned mode = order ^ (it & 1);
      bool picture = it >= 50;
      auto t = Clock::now();
      frame.mode = mode; // The final three renders record the textured result
                         // and two diagnostic controls.
      frame.shadows = it != 52;
      frame.textured = it != 51;
      auto cmd = SDL_AcquireGPUCommandBuffer(dev);
      verify(cmd, "command");
      SDL_GPUColorTargetInfo ci = {};
      ci.texture = color;
      ci.clear_color = {0, 0, 0, 0};
      ci.load_op = SDL_GPU_LOADOP_CLEAR;
      ci.store_op = SDL_GPU_STOREOP_STORE;
      SDL_GPUDepthStencilTargetInfo di = {};
      di.texture = depth;
      di.clear_depth = 1;
      di.load_op = SDL_GPU_LOADOP_CLEAR;
      di.store_op = SDL_GPU_STOREOP_DONT_CARE;
      auto pass = SDL_BeginGPURenderPass(cmd, &ci, 1, &di);
      SDL_BindGPUGraphicsPipeline(pass, pipeline);
      SDL_GPUBufferBinding bind = {vb[mode], 0};
      SDL_BindGPUVertexBuffers(pass, 0, &bind, 1);
      SDL_BindGPUFragmentStorageBuffers(pass, 0, storage, 3);
      camera.projectFromWorld = mode;
      SDL_PushGPUVertexUniformData(cmd, 0, &camera, sizeof camera);
      SDL_PushGPUFragmentUniformData(cmd, 0, &frame, sizeof frame);
      SDL_DrawGPUPrimitives(pass, count[mode], 1, 0, 0);
      SDL_EndGPURenderPass(pass);
      if (picture) {
        auto cp = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTextureRegion region = {};
        region.texture = color;
        region.w = w;
        region.h = h;
        region.d = 1;
        SDL_GPUTextureTransferInfo dest = {transfer, 0, (Uint32)w, (Uint32)h};
        SDL_DownloadFromGPUTexture(cp, &region, &dest);
        SDL_EndGPUCopyPass(cp);
      }
      // One pass in flight makes each fenced interval attributable to this
      // draw.
      auto fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
      verify(fence, "submit");
      double submit = elapsed(t);
      verify(SDL_WaitForGPUFences(dev, true, &fence, 1), "wait");
      double total = elapsed(t);
      SDL_ReleaseGPUFence(dev, fence);
      if (it >= 0 && !picture)
        fprintf(stats, "%d,%d,%.6f,%.6f\n", it, mode, submit, total);
      if (picture) {
        void *pixels = SDL_MapGPUTransferBuffer(dev, transfer, false);
        verify(pixels, "map read");
        auto file =
            prefix + std::to_string(mode) + "-" + std::to_string(it) + ".rgba";
        verify(SDL_SaveFile(file.c_str(), pixels, w * h * 4), "save");
        SDL_UnmapGPUTransferBuffer(dev, transfer);
      }
    }
  fclose(stats);
  SDL_ReleaseGPUTransferBuffer(dev, transfer);
  for (auto buffer : storage)
    SDL_ReleaseGPUBuffer(dev, buffer);
  for (auto buffer : vb)
    SDL_ReleaseGPUBuffer(dev, buffer);
  SDL_ReleaseGPUGraphicsPipeline(dev, pipeline);
  SDL_ReleaseGPUShader(dev, vs);
  SDL_ReleaseGPUShader(dev, ps);
  SDL_ReleaseGPUTexture(dev, color);
  SDL_ReleaseGPUTexture(dev, depth);
  SDL_DestroyGPUDevice(dev);
  SDL_Quit();
  return 0;
} catch (std::exception const &e) {
  puts(e.what());
  return 1;
}
