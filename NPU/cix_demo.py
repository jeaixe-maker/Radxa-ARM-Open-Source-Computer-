import os, sys, time
os.environ.setdefault("AIPU_LIB_PATH", "/usr/local/lib/libaipudrv.so")
import libnoe, numpy as np

def freq():
    try: return int(open('/sys/class/devfreq/CIXH4000:00/cur_freq').read())/1e9
    except Exception: return -1.0

def irq():
    for l in open('/proc/interrupts'):
        if 'aipu' in l:
            return sum(int(x) for x in l.split()[1:13])
    return -1

def main(model, n=100):
    npu = libnoe.NPU()
    if npu.noe_init_context() != libnoe.NOE_STATUS_SUCCESS:
        sys.exit("init 失败")
    st, gid = npu.noe_load_graph(model)
    if st != libnoe.NOE_STATUS_SUCCESS:
        sys.exit(f"load_graph 失败: {npu.noe_get_error_message(st)}")
    st, job = npu.noe_create_job(gid, libnoe.noe_create_job_cfg_t())
    if st != libnoe.NOE_STATUS_SUCCESS:
        sys.exit(f"create_job 失败: {npu.noe_get_error_message(st)}")

    d = npu.noe_get_tensor_descriptor(gid, libnoe.NOE_TENSOR_TYPE_INPUT, 0)
    dt = {libnoe.NOE_DATA_TYPE_U8: np.uint8, libnoe.NOE_DATA_TYPE_F32: np.float32,
          libnoe.NOE_DATA_TYPE_F16: np.float16}.get(d.data_type, np.uint8)
    x = np.random.rand(1, d.size).astype(dt) if dt != np.uint8 else \
        np.random.randint(0, 256, (1, d.size), dtype=np.uint8)

    npu.noe_load_tensor(job, 0, x)
    npu.noe_job_infer_sync(job, -1)          # 预热
    i0, f0 = irq(), freq()
    t = time.perf_counter()
    for _ in range(n):
        npu.noe_load_tensor(job, 0, x)
        npu.noe_job_infer_sync(job, -1)
    el = time.perf_counter() - t
    i1, f1 = irq(), freq()
    out = npu.noe_get_tensor(job, libnoe.NOE_TENSOR_TYPE_OUTPUT, 0)[1]
    print(f"模型   : {os.path.basename(model)}  (输入 {d.size} 字节/{d.data_type})")
    print(f"输出   : shape={out.shape} dtype={out.dtype}")
    print(f"性能   : {el/n*1000:.2f} ms/次, {n/el:.1f} FPS  ({n} 次)")
    print(f"NPU    : {f0:.2f}->{f1:.2f} GHz, aipu 中断 +{i1-i0} ({(i1-i0)/n:.0f}/次)")
    npu.noe_deinit_context()

if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "/tmp/yolov8n.cix",
         int(sys.argv[2]) if len(sys.argv) > 2 else 100)
