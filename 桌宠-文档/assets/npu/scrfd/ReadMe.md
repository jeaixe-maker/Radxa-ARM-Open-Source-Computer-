# scrfd + arcface

## Model details

### scrfd
SCRFD is an efficient high accuracy face detection approach which initially described in Arxiv, and accepted by ICLR-2022.
The based model implementation can found [here](https://github.com/deepinsight/insightface/blob/master/detection/scrfd/tools/scrfd.py).

Research Paper :  [Deep Learning for Face Detection](https://arxiv.org/pdf/2105.04714)

---
* Domain : Face Recognition
* Model_origin : [scrfd](https://github.com/deepinsight/insightface/tree/master/detection/scrfd)
* Binary Model : [scrfd.cix]()
* Input : 1x3x640x640
* Output : [12800,1],[3200,1],[800,1],[12800,4],[3200,4],[800,4],[12800,10],[3200,10],[800,10]
* Params : SCRFD_2.5G : 0.67M
           SCRFD_10G  : 3.86M
* Model Size : SCRFD_2.5G : 3.2M
               SCRFD_10G  : 16.5M
---

### arcface
The "arcface_torch" repository is the official implementation of the ArcFace algorithm.
The based model implamentation can found [here](https://github.com/deepinsight/insightface/blob/master/recognition/arcface_torch/inference.py).

Research Paper :  [Deep Learning for Face Recognition](https://arxiv.org/pdf/1801.07698)

---
* Domain : Face Recognition
* Model_origin : [arcface](https://github.com/deepinsight/insightface/tree/master/recognition/arcface_torch)
* Binary Model : [arcface.cix]()
* Input : 3x112x112
* Output : 1x512
* Model Size : w600k_mbf : 13.2M
               w600k_r50 : 170.2M
---
## Performance
Inference time: SCRFD_2.5G: 4.2ms @(P1 NPU 1200MHz/DDR 5500)
                SCRFD_10G : 4.5ms @(P1 NPU 1200MHz/DDR 5500)
                w600k_mbf : 16.3ms @(P1 NPU 1200MHz/DDR 5500)
                w600k_r50 : 17.0ms @(P1 NPU 1200MHz/DDR 5500)
## Project struct
```
├── cfg # quantization config file
├── datasets # calibration dataset and input datas
├── model # model which quantize
├── test_data # test image for inference
├── arcface.cix
├── arcface_npu.py
├── arcface_onnx.py
├── scrfd.cix
├── scrfd_npu.py
├── scrfd_onnx.py
├── inference_npu.py # inference on npu
├── inference_onnx.py # inference on onnxruntime
├── helpers.py
├── ReadMe.md
└── requirements.txt

```
## Inference with onnxruntime
Please refer to inference_onnx.py which uses onnxruntime to do inference.
python3 inference_onnx.py --det_onnx_path ./model/det_10g.onnx --rec_onnx_path ./model/w600k_r50.onnx --faces-dir ./datasets/faces --image_path test_data

```
## Quantize model and export on-device binary
cixbuild cfg/onnx_scrfdbuild.cfg
cixbuild cfg/onnx_arcfacebuild.cfg
```
## Inference on NPU
Run binary model on CIX P1.
First copy the compiled file **scrfd.cix**,**arcface.cix**, **test_data** & **inference_npu.py** to the CIX P1 Linux rootfs. then run the inference_npu.py script.
```
python3 inference_npu.py --det_model_path ./scrfd.cix --rec_model_path ./arcface.cix --faces-dir ./datasets/faces --image_path test_data
```
## License
* The license for the original model of insightface can be found [here](https://github.com/deepinsight/insightface/tree/master)
* The compiled model, compile config files and associated inference code follow SPDX-License-Identifier: Apache-2.0