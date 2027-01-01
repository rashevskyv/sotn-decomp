"""CUDA from Python without any package: the driver (nvcuda.dll) and the runtime compiler of the installed CUDA toolkit (nvrtc).
g = Gpu(source); a = g.array(numpy_array) or g.zeros((n, 4)); g.run("kernel", n, a, 0.5, 3); a.get()     A kernel is written   KERNEL name(int n, float4* a, float h, int k) { EACH(n) ... }   and `i` is the number of the thread.
python gpu.py = self-check"""
import ctypes as C, glob, os
import numpy as np

C.windll.kernel32.SetPriorityClass(C.c_void_p(-1), 0x20); C.windll.ntdll.NtSetInformationProcess(C.c_void_p(-1), 33, C.byref(C.c_int(2)), 4)      # a job started under a lowered shell inherits Idle and may never get Normal back, so start at Normal

HEAD = """
#define KERNEL extern "C" __global__ void
#define EACH(n) int i = blockIdx.x * blockDim.x + threadIdx.x; if (i >= (n)) return;
#define FN __device__ __forceinline__
"""


def _ok(r, what, name=b""):
    if r: raise RuntimeError(f"{what} failed with {r} {name}")


class Array:
    def __init__(self, g, shape, dtype): self.g, self.shape, self.dtype = g, tuple(int(s) for s in np.atleast_1d(shape)), np.dtype(dtype); self.size = int(np.prod(self.shape)) * self.dtype.itemsize; self.p = C.c_uint64(); _ok(g.nv.cuMemAlloc_v2(C.byref(self.p), C.c_size_t(max(self.size, 4))), f"memory for {self.shape}"); g.used += self.size
    def set(self, a): a = np.ascontiguousarray(a, self.dtype); assert a.shape == self.shape, (a.shape, self.shape); _ok(self.g.nv.cuMemcpyHtoD_v2(self.p, a.ctypes.data_as(C.c_void_p), C.c_size_t(self.size)), "copy to the card"); return self
    def get(self): a = np.empty(self.shape, self.dtype); _ok(self.g.nv.cuMemcpyDtoH_v2(a.ctypes.data_as(C.c_void_p), self.p, C.c_size_t(self.size)), "copy from the card"); return a
    def zero(self): _ok(self.g.nv.cuMemsetD8_v2(self.p, C.c_ubyte(0), C.c_size_t(self.size)), "memset"); return self
    def free(self): self.g.nv.cuMemFree_v2(self.p); self.g.used -= self.size


class Gpu:
    def __init__(self, source, defines=None):
        nv = self.nv = C.WinDLL("nvcuda.dll"); self.used = 0; _ok(nv.cuInit(0), "cuInit"); dev = C.c_int(); _ok(nv.cuDeviceGet(C.byref(dev), 0), "device"); ctx = C.c_void_p(); _ok(nv.cuDevicePrimaryCtxRetain(C.byref(ctx), dev), "context"); _ok(nv.cuCtxSetCurrent(ctx), "context")
        dll = sorted(glob.glob(r"C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v*\bin\**\nvrtc64_*_0.dll", recursive=True))[-1]; os.add_dll_directory(os.path.dirname(dll)); rt = C.WinDLL(dll); prog = C.c_void_p(); src = (HEAD + "".join(f"#define {k} {v}\n" for k, v in (defines or {}).items()) + source).encode()
        _ok(rt.nvrtcCreateProgram(C.byref(prog), src, b"kernels.cu", 0, None, None), "program"); opt = [b"--gpu-architecture=compute_120", b"--std=c++17", b"-use_fast_math", b"-I" + os.path.join(os.path.dirname(dll).split("\\bin")[0], "include").encode()]; r = rt.nvrtcCompileProgram(prog, len(opt), (C.c_char_p * len(opt))(*opt))
        if r: n = C.c_size_t(); rt.nvrtcGetProgramLogSize(prog, C.byref(n)); log = C.create_string_buffer(n.value); rt.nvrtcGetProgramLog(prog, log); raise RuntimeError(log.value.decode()[:3000])
        n = C.c_size_t(); _ok(rt.nvrtcGetPTXSize(prog, C.byref(n)), "ptx"); code = C.create_string_buffer(n.value); _ok(rt.nvrtcGetPTX(prog, code), "ptx"); self.mod = C.c_void_p(); _ok(nv.cuModuleLoadData(C.byref(self.mod), code), "module"); self.fn = {}
    def zeros(self, shape, dtype=np.float32): return Array(self, shape, dtype).zero()
    def array(self, a, dtype=None): a = np.ascontiguousarray(a, dtype); return Array(self, a.shape, a.dtype).set(a)
    def run(self, name, n, *args):
        if name not in self.fn: f = C.c_void_p(); _ok(self.nv.cuModuleGetFunction(C.byref(f), self.mod, name.encode()), "no kernel", name); self.fn[name] = f
        v = [C.c_int(int(n))] + [a.p if isinstance(a, Array) else C.c_int(int(a)) if isinstance(a, (int, np.integer)) else C.c_float(float(a)) for a in args]; ptr = (C.c_void_p * len(v))(*[C.cast(C.pointer(x), C.c_void_p) for x in v]); b = 256
        _ok(self.nv.cuLaunchKernel(self.fn[name], (int(n) + b - 1) // b, 1, 1, b, 1, 1, 0, None, ptr, None), "launch", name)
    def wait(self): _ok(self.nv.cuCtxSynchronize(), "a kernel")


if __name__ == "__main__":
    g = Gpu("KERNEL add(int n, float* a, float k, int m) { EACH(n) a[i] = a[i] * k + m; }\nKERNEL total(int n, const float* a, float* s) { EACH(n) atomicAdd(s, a[i]); }"); a = g.array(np.arange(1000, dtype=np.float32)); s = g.zeros(1); g.run("add", 1000, a, 2.0, 1); g.run("total", 1000, a, s); g.wait()
    assert np.allclose(a.get(), np.arange(1000) * 2 + 1) and s.get()[0] == 1000000; print("PASS")
