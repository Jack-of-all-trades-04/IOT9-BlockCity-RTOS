#pragma once

// ============================================================================
// ESP32-CAM FOMO Configuration & Operating Modes (7-Class 22x23 Grid)
// ============================================================================

#define CAM_OPERATING_MODE_CAPTURE   1
#define CAM_OPERATING_MODE_INFERENCE 2

// Switch to CAM_OPERATING_MODE_CAPTURE when collecting LEGO training photos.
// Switch to CAM_OPERATING_MODE_INFERENCE for live city operation.
#define CAM_MODE CAM_OPERATING_MODE_INFERENCE

// 1 = Run exported 7-class Edge Impulse FOMO library (lib/Novanest-project-1_inferencing)
#define USE_EDGE_IMPULSE_FOMO 1

#define FOMO_CONFIDENCE_THRESHOLD    0.42f
#define USE_TWO_FRAME_FILTER         0     // 0 = immediate report (halves latency; v3 has 0 cross-class error)
#define VISION_SCAN_INTERVAL_MS      200
#define CAM_SOFT_FILL_DUTY           12    // Gentle ~5% fill to avoid glossy baseplate glare; live slider /flash?duty=0..255
#define CAM_FLASH_LEDC_CHANNEL       7     // Isolated from OV2640 XCLK (LEDC channel 0)
#define DISABLE_BROWNOUT_DETECTOR    1     // Prevents 2s USB brownout boot-loops on ESP32-CAM-MB
