// The small part of Valve's OpenVR driver ABI this driver needs, declared from its documented
// interface versions. Layouts are asserted below and exercised against a real vrserver in tests.
#pragma once
#include <cstddef>
#include <cstdint>

namespace vr {
struct HmdQuaternion_t {
  double w, x, y, z;
};

struct HmdMatrix34_t {
  float m[3][4];
};

struct HmdMatrix44_t {
  float m[4][4];
};

struct HmdVector2_t {
  float v[2];
};

struct DistortionCoordinates_t {
  float rfRed[2], rfGreen[2], rfBlue[2];
};

struct DriverPose_t {
  double poseTimeOffset;
  HmdQuaternion_t qWorldFromDriverRotation;
  double vecWorldFromDriverTranslation[3];
  HmdQuaternion_t qDriverFromHeadRotation;
  double vecDriverFromHeadTranslation[3];
  double vecPosition[3], vecVelocity[3], vecAcceleration[3];
  HmdQuaternion_t qRotation;
  double vecAngularVelocity[3], vecAngularAcceleration[3];
  int32_t result;
  bool poseIsValid, willDriftInYaw, shouldApplyHeadModel, deviceIsConnected;
};

static_assert(sizeof(DriverPose_t) == 0x118);

enum { TrackingResult_Running_OK = 200, TrackingResult_Running_OutOfRange = 201 };

enum {
  TrackedDeviceClass_HMD = 1,
  TrackedDeviceClass_Controller = 2,
  TrackedDeviceClass_GenericTracker = 3,
  TrackedDeviceClass_DisplayRedirect = 5
};

enum { TrackedControllerRole_LeftHand = 1, TrackedControllerRole_RightHand = 2, TrackedControllerRole_OptOut = 3 };

enum { VRInitError_None = 0, VRInitError_Init_InterfaceNotFound = 105, VRInitError_Init_HmdNotFound = 108 };

enum {
  VREvent_LensDistortionChanged = 110,
  VREvent_SceneApplicationChanged = 404,
  VREvent_DashboardActivated = 502,
  VREvent_DashboardDeactivated = 503,
  VREvent_Input_HapticVibration = 1700
};

enum Prop : int32_t {
  // VRLinkClientHMDSupportsRoomSetupRequests_Bool: without it the menu offers the steps and then refuses them
  Prop_SupportsInHMDRoomSetup = 11003, // not in Valve's openvr.h; the name is in SteamVR's own menus (2.19)
  Prop_SupportsRoomSetupRequests = 11004,
  Prop_TrackingSystemName = 1000,
  Prop_ModelNumber = 1001,
  Prop_SerialNumber = 1002,
  Prop_RenderModelName = 1003,
  Prop_WillDriftInYaw = 1004,
  Prop_ManufacturerName = 1005,
  Prop_HardwareRevision = 1007,
  Prop_DeviceIsWireless = 1010,
  Prop_DeviceBatteryPercentage = 1012,
  Prop_FirmwareVersion = 1018,
  Prop_FPGAVersion = 1019,
  Prop_BlockServerShutdown = 1023,
  Prop_ContainsProximitySensor = 1025,
  Prop_DeviceProvidesBatteryStatus = 1026,
  Prop_DeviceClass = 1029,
  Prop_HasCamera = 1030,
  Prop_DriverVersion = 1031,
  Prop_RegisteredDeviceType = 1036,
  Prop_InputProfilePath = 1037,
  Prop_NumCameras = 1039,
  Prop_CameraFrameLayout = 1040,
  Prop_CameraStreamFormat = 1041,
  Prop_AllowCameraToggle = 1055,
  Prop_SecondsFromVsyncToPhotons = 2001,
  Prop_DisplayFrequency = 2002,
  Prop_UserIpdMeters = 2003,
  Prop_CurrentUniverseId = 2004,
  Prop_IsOnDesktop = 2007,
  Prop_EdidVendorID = 2011,
  Prop_EdidProductID = 2015,
  Prop_CameraToHeadTransform = 2016,
  Prop_UserHeadToEyeDepthMeters = 2026,
  Prop_CameraFirmwareVersion = 2027,
  Prop_DisplayAllowNightMode = 2037,
  Prop_DisplayDebugMode = 2044,
  Prop_SupportsPrismCorrection = 2135,
  Prop_DriverProvidedChaperonePath = 2048,
  Prop_CameraToHeadTransforms = 2055, // one for each camera
  Prop_AudioPlayback = 2300,
  Prop_AudioRecording = 2301, // ids of the headset's own sound devices
  Prop_ControllerRoleHint = 3007,
  Prop_NamedIconPathDeviceOff = 5001,
  Prop_DisplayHiddenArea_Start = 5100, // + 2 * mesh type + eye
  Prop_UserConfigPath = 6000,          // of the driver itself
  Prop_ControllerType = 7000
};

typedef uint64_t PropertyContainerHandle_t, VRInputComponentHandle_t;

struct PropertyWrite_t {
  Prop prop;
  int32_t writeType, eSetError;
  void *pvBuffer;
  uint32_t unBufferSize, unTag;
  int32_t eError;
};

static_assert(sizeof(PropertyWrite_t) == 0x28);

struct PropertyRead_t {
  Prop prop;
  void *pvBuffer;
  uint32_t unBufferSize, unTag, unRequiredBufferSize;
  int32_t eError;
};

static_assert(sizeof(PropertyRead_t) == 0x20);
#ifndef _WIN32
#pragma pack(push, 4) // SteamVR for Linux packs its events like this, for historical reasons
#endif
struct VREvent_HapticVibration_t {
  uint64_t containerHandle, componentHandle;
  float fDurationSeconds, fFrequency, fAmplitude;
};

struct VREvent_t {
  uint32_t eventType, trackedDeviceIndex;
  float eventAgeSeconds;

  union {
    VREvent_HapticVibration_t haptic;

    struct {
      uint32_t pid, oldPid;
    } process;

    uint8_t raw[48];
  } data;
};
#ifdef _WIN32
static_assert(sizeof(VREvent_t) == 0x40);
#else
#pragma pack(pop)
static_assert(sizeof(VREvent_t) == 0x3C && offsetof(VREvent_t, data) == 12 &&
              offsetof(VREvent_HapticVibration_t, fDurationSeconds) == 16);
#endif

struct VRBoneTransform_t {
  float pos[4];
  float w, x, y, z;
};

static_assert(sizeof(VRBoneTransform_t) == 32);

struct IVRDriverContext {
  virtual void *GetGenericInterface(const char *, int32_t *err = nullptr) = 0;
  virtual uint64_t GetDriverHandle() = 0;
};

struct IVRDriverLog {
  static constexpr auto Version = "IVRDriverLog_001";
  virtual void Log(const char *) = 0;
};

struct IVRSettings {
  static constexpr auto Version = "IVRSettings_003";
  virtual const char *GetSettingsErrorNameFromEnum(int32_t) = 0;
  virtual void SetBool(const char *section, const char *key, bool, int32_t *err = nullptr) = 0;
  virtual void SetInt32(const char *section, const char *key, int32_t, int32_t *err = nullptr) = 0;
  virtual void SetFloat(const char *section, const char *key, float, int32_t *err = nullptr) = 0;
  virtual void SetString(const char *section, const char *key, const char *, int32_t *err = nullptr) = 0;
  virtual bool GetBool(const char *section, const char *key, int32_t *err = nullptr) = 0;
  virtual int32_t GetInt32(const char *section, const char *key, int32_t *err = nullptr) = 0;
  virtual float GetFloat(const char *section, const char *key, int32_t *err = nullptr) = 0;
  virtual void GetString(const char *section, const char *key, char *, uint32_t, int32_t *err = nullptr) = 0;
};

struct PathWrite_t {
  uint64_t ulPath;
  int32_t writeType, eSetError;
  void *pvBuffer;
  uint32_t unBufferSize, unTag;
  int32_t eError;
  const char *pszPath;
  bool bPostEvents, bValueChanged;
};

static_assert(sizeof(PathWrite_t) == 56);

struct IVRPaths { // only in Valve's openvr_capi.h
  static constexpr auto Version = "IVRPaths_002";
  // the container of SteamVR's own windows (their "/vrgamepadui/..." values are in it, 2.19.7). Others take values too,
  // but no window sees them
  static constexpr uint64_t Root = 6ull << 32;
  virtual int32_t ReadPathBatch(uint64_t root, void *, uint32_t) = 0;
  virtual int32_t WritePathBatch(uint64_t root, PathWrite_t *, uint32_t) = 0;
  virtual int32_t StringToHandle(uint64_t *, const char *) = 0;
  virtual int32_t HandleToString(uint64_t, char *, uint32_t, uint32_t *) = 0;
};

struct IVRBlockQueue { // a ring of memory blocks other programs can read; only in Valve's openvr_capi.h
  static constexpr auto Version = "IVRBlockQueue_005";
  virtual int32_t Create(uint64_t *queue, const char *path, uint32_t dataSize, uint32_t headerSize, uint32_t count,
                         uint32_t flags) = 0;
  virtual int32_t Connect(uint64_t *queue, const char *path) = 0;
  virtual int32_t Destroy(uint64_t queue) = 0;
  virtual int32_t AcquireWriteOnlyBlock(uint64_t queue, uint64_t *block, void **) = 0;
  virtual int32_t ReleaseWriteOnlyBlock(uint64_t queue, uint64_t block) = 0;
  virtual int32_t WaitAndAcquireReadOnlyBlock(uint64_t queue, uint64_t *block, const void **, int32_t which,
                                              uint32_t ms) = 0;
  virtual int32_t AcquireReadOnlyBlock(uint64_t queue, uint64_t *block, const void **, int32_t which) = 0;
  virtual int32_t ReleaseReadOnlyBlock(uint64_t queue, uint64_t block) = 0;
  virtual int32_t QueueHasReader(uint64_t queue, bool *) = 0;
};

struct IVRProperties {
  static constexpr auto Version = "IVRProperties_001";
  virtual int32_t ReadPropertyBatch(PropertyContainerHandle_t, void *, uint32_t) = 0;
  virtual int32_t WritePropertyBatch(PropertyContainerHandle_t, PropertyWrite_t *, uint32_t) = 0;
  virtual const char *GetPropErrorNameFromEnum(int32_t) = 0;
  virtual PropertyContainerHandle_t TrackedDeviceToPropertyContainer(uint32_t) = 0;
};

struct IVRDriverInput {
  static constexpr auto Version = "IVRDriverInput_003";
  virtual int32_t CreateBooleanComponent(PropertyContainerHandle_t, const char *, VRInputComponentHandle_t *) = 0;
  virtual int32_t UpdateBooleanComponent(VRInputComponentHandle_t, bool, double) = 0;
  virtual int32_t CreateScalarComponent(PropertyContainerHandle_t, const char *, VRInputComponentHandle_t *,
                                        int32_t type, int32_t units) = 0;
  virtual int32_t UpdateScalarComponent(VRInputComponentHandle_t, float, double) = 0;
  virtual int32_t CreateHapticComponent(PropertyContainerHandle_t, const char *, VRInputComponentHandle_t *) = 0;
  virtual int32_t CreateSkeletonComponent(PropertyContainerHandle_t, const char *name, const char *skeleton,
                                          const char *basePose, int32_t level, const VRBoneTransform_t *gripLimit,
                                          uint32_t count, VRInputComponentHandle_t *) = 0;
  virtual int32_t UpdateSkeletonComponent(VRInputComponentHandle_t, int32_t motionRange, const VRBoneTransform_t *,
                                          uint32_t count) = 0;
};

struct IVRDriverInput4 : IVRDriverInput { // newer SteamVR versions: poses that move against their device
  static constexpr auto Version = "IVRDriverInput_004";
  virtual int32_t CreatePoseComponent(PropertyContainerHandle_t, const char *, VRInputComponentHandle_t *) = 0;
  virtual int32_t UpdatePoseComponent(VRInputComponentHandle_t, const HmdMatrix34_t *offset, double) = 0;
};

struct ITrackedDeviceServerDriver {
  static constexpr auto Version = "ITrackedDeviceServerDriver_005";
  virtual int32_t Activate(uint32_t) = 0;
  virtual void Deactivate() = 0;
  virtual void EnterStandby() = 0;
  virtual void *GetComponent(const char *) = 0;
  virtual void DebugRequest(const char *, char *, uint32_t) = 0;
  virtual DriverPose_t GetPose() = 0;
};

struct IVRDisplayComponent {
  static constexpr auto Version = "IVRDisplayComponent_002";
  virtual void GetWindowBounds(int32_t *x, int32_t *y, uint32_t *w, uint32_t *h) = 0;
  virtual bool IsDisplayOnDesktop() = 0;
  virtual bool IsDisplayRealDisplay() = 0;
  virtual void GetRecommendedRenderTargetSize(uint32_t *w, uint32_t *h) = 0;
  virtual void GetEyeOutputViewport(int32_t eye, uint32_t *x, uint32_t *y, uint32_t *w, uint32_t *h) = 0;
  virtual void GetProjectionRaw(int32_t eye, float *l, float *r, float *t, float *b) = 0;
  virtual DistortionCoordinates_t ComputeDistortion(int32_t eye, float u, float v) = 0;
};

enum {
  CameraFormat_NV12 = 2,
  CameraFormat_RGB24 = 3,
  CameraFormat_YUYV16 = 5,
  CameraFormat_MJPEG = 7,
  CameraFormat_RGBX32 = 8
};

struct TrackedDevicePose_t {
  HmdMatrix34_t mDeviceToAbsoluteTracking;
  float vVelocity[3], vAngularVelocity[3];
  int32_t eTrackingResult;
  bool bPoseIsValid, bDeviceIsConnected;
};

static_assert(sizeof(TrackedDevicePose_t) == 80);

struct alignas(8) CameraVideoStreamFrame_t {
  int32_t nStreamFormat;
  uint32_t nWidth, nHeight, nImageDataSize, nFrameSequence, nBufferIndex, nBufferCount, nExposureTime,
      nISPFrameTimeStamp, nISPReferenceTimeStamp, nSyncCounter, nCamSyncEvents, nISPSyncEvents;
  double flReferenceCamSyncTime, flFrameElapsedTime, flFrameDeliveryRate, flFrameCaptureTime_DriverAbsolute,
      flFrameCaptureTime_ServerRelative;
  uint64_t nFrameCaptureTicks_ServerAbsolute;
  double flFrameCaptureTime_ClientRelative, flSyncMarkerError;
  TrackedDevicePose_t RawTrackedDevicePose;
  uint64_t pImageData;
};

static_assert(sizeof(CameraVideoStreamFrame_t) == 208);

struct ICameraVideoSinkCallback {
  virtual void OnCameraVideoSinkCallback() = 0;
};

struct IVRCameraComponent {
  static constexpr auto Version = "IVRCameraComponent_003";
  virtual bool GetCameraFrameDimensions(int32_t format, uint32_t *w, uint32_t *h) = 0;
  virtual bool GetCameraFrameBufferingRequirements(int *count, uint32_t *size) = 0;
  virtual bool SetCameraFrameBuffering(int count, void **, uint32_t size) = 0;
  virtual bool SetCameraVideoStreamFormat(int32_t) = 0;
  virtual int32_t GetCameraVideoStreamFormat() = 0;
  virtual bool StartVideoStream() = 0;
  virtual void StopVideoStream() = 0;
  virtual bool IsVideoStreamActive(bool *paused, float *elapsed) = 0;
  virtual const CameraVideoStreamFrame_t *GetVideoStreamFrame() = 0;
  virtual void ReleaseVideoStreamFrame(const CameraVideoStreamFrame_t *) = 0;
  virtual bool SetAutoExposure(bool) = 0;
  virtual bool PauseVideoStream() = 0;
  virtual bool ResumeVideoStream() = 0;
  virtual bool GetCameraDistortion(uint32_t camera, float u, float v, float *x, float *y) = 0;
  virtual bool GetCameraProjection(uint32_t camera, int32_t type, float n, float f, HmdMatrix44_t *) = 0;
  virtual bool SetFrameRate(int, int) = 0;
  virtual bool SetCameraVideoSinkCallback(ICameraVideoSinkCallback *) = 0;
  virtual bool GetCameraCompatibilityMode(int32_t *) = 0;
  virtual bool SetCameraCompatibilityMode(int32_t) = 0;
  virtual bool GetCameraFrameBounds(int32_t type, uint32_t *l, uint32_t *t, uint32_t *w, uint32_t *h) = 0;
  virtual bool GetCameraIntrinsics(uint32_t camera, int32_t type, HmdVector2_t *focal, HmdVector2_t *centre,
                                   int32_t *kind, double *k) = 0;
};

struct IVRServerDriverHost {
  static constexpr auto Version = "IVRServerDriverHost_006";
  virtual bool TrackedDeviceAdded(const char *serial, int32_t cls, ITrackedDeviceServerDriver *) = 0;
  virtual void TrackedDevicePoseUpdated(uint32_t, const DriverPose_t &, uint32_t size) = 0;
  virtual void VsyncEvent(double) = 0;
  virtual void VendorSpecificEvent(uint32_t, int32_t type, const void *data, double offset) = 0;
  virtual bool IsExiting() = 0;
  virtual bool PollNextEvent(VREvent_t *, uint32_t size) = 0;
  virtual void GetRawTrackedDevicePoses(float, void *, uint32_t) = 0;
  virtual void RequestRestart(const char *, const char *, const char *, const char *) = 0;
  virtual uint32_t GetFrameTimings(void *, uint32_t) = 0;
  virtual void SetDisplayEyeToHead(uint32_t, const HmdMatrix34_t &l, const HmdMatrix34_t &r) = 0;
};

struct IVRCompositorPluginProvider {
  static constexpr auto Version = "IVRCompositorPluginProvider_001";
  virtual int32_t Init(IVRDriverContext *) = 0;
  virtual void Cleanup() = 0;
  virtual const char *const *GetInterfaceVersions() = 0;
  virtual void *GetComponent(const char *) = 0;
};

struct IServerTrackedDeviceProvider {
  static constexpr auto Version = "IServerTrackedDeviceProvider_004";
  virtual int32_t Init(IVRDriverContext *) = 0;
  virtual void Cleanup() = 0;
  virtual const char *const *GetInterfaceVersions() = 0;
  virtual void RunFrame() = 0;
  virtual bool ShouldBlockStandbyMode() = 0;
  virtual void EnterStandby() = 0;
  virtual void LeaveStandby() = 0;
};
} // namespace vr
