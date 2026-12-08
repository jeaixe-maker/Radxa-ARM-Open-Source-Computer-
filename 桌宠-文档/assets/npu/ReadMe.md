# centerface

## Model details

### centerface
centerface is an efficient high accuracy face detection approach which initially described in Arxiv, and accepted by ICLR-2019.
The based model implementation can found [here](https://github.com/Star-Clouds/CenterFace/blob/master/prj-python/centerface.py).

Research Paper :  [CenterFace: Joint Face Detection and Alignment Using Face as Point](https://arxiv.org/abs/1911.03599)

---
* Domain : Face Detection
* Model_origin : [centerface](https://github.com/Star-Clouds/CenterFace/blob/master/models/onnx/)
* Binary Model : [centerface.cix]()
* Input : 1x3x640x640
* Output : [1,1,160,160],[1,2,160,160],[1,2,160,160],[1,10,160,160]
* Model Size : centerface.onnx : 7.5M
---
## Performance
Inference time: centerface: 33ms @(P1 NPU 1200MHz/DDR 5500)

## Project struct
```
├── centerface.cix
├── cfg
├── datasets
├── inference_npu.py   # inference on npu
├── inference_onnx.py  # inference on onnxruntime
├── model
├── ReadMe.md
└── test_data

```
## Inference with onnxruntime
Please refer to inference_onnx.py which uses onnxruntime to do inference.
```
python3 inference_onnx.py
```
## Quantize model and export on-device binary
```
cixbuild cfg/onnx_centerfacebuild.cfg
```

## Inference on NPU
Run binary model on CIX P1.

First copy the compiled file **centerface.cix**, **test_data** & **inference_npu.py** to the CIX P1 Linux rootfs. then run the inference_npu.py script.
```
python3 inference_npu.py
```
## License
* The license for the original model of insightface can be found [here](https://github.com/Star-Clouds/CenterFace/blob/master/LICENSE)
* The compiled model, compile config files and associated inference code follow SPDX-License-Identifier: Apache-2.0