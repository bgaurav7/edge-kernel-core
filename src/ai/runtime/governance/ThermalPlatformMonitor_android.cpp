#if defined(__ANDROID__)

#include "ThermalPlatformMonitor.h"

#include "../host/RuntimeHost.h"

#include <android/api-level.h>
#if __ANDROID_API__ >= __ANDROID_API_R__
#include <android/thermal.h>
#endif
#include <jni.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>
#include <thread>

namespace gluecodium::jni {
JavaVM* get_java_vm() noexcept;
}

namespace edgekernel::ai::runtime {

namespace {

constexpr auto kHeadroomPollInterval = std::chrono::seconds(10);

std::once_flag g_start_once;
std::atomic<bool> g_stop{false};
std::thread g_poll_thread;
std::mutex g_thread_mutex;

std::mutex g_thermal_mutex;
#if __ANDROID_API__ >= __ANDROID_API_R__
AThermalManager* g_thermal_manager = nullptr;
#endif
[[maybe_unused]] float g_last_headroom = 0.f;
std::atomic<bool> g_headroom_valid{false};
std::atomic<bool> g_thermal_api_supported{false};

void poll_thermal_headroom();

#if __ANDROID_API__ >= __ANDROID_API_R__

ThermalState map_athermal_status(AThermalStatus status) {
  switch (status) {
    case ATHERMAL_STATUS_LIGHT:
      return ThermalState::FAIR;
    case ATHERMAL_STATUS_MODERATE:
      return ThermalState::SERIOUS;
    case ATHERMAL_STATUS_SEVERE:
      return ThermalState::SERIOUS;
    case ATHERMAL_STATUS_CRITICAL:
      return ThermalState::CRITICAL;
    case ATHERMAL_STATUS_EMERGENCY:
      return ThermalState::EMERGENCY;
    case ATHERMAL_STATUS_SHUTDOWN:
      return ThermalState::SHUTDOWN;
    case ATHERMAL_STATUS_NONE:
    case ATHERMAL_STATUS_ERROR:
    default:
      return ThermalState::NOMINAL;
  }
}

// ADPF heuristics when status stays NONE on some devices (see Android Thermal API docs).
ThermalState effective_thermal_state(AThermalStatus status, float headroom,
                                       bool headroom_valid) {
  ThermalState mapped = map_athermal_status(status);

  if (!headroom_valid || std::isnan(headroom)) {
    return mapped;
  }

  if (headroom > 1.0f) {
    return ThermalState::CRITICAL;
  }

  if (status == ATHERMAL_STATUS_NONE || status == ATHERMAL_STATUS_ERROR) {
    if (headroom > 0.95f) {
      return ThermalState::SERIOUS;
    }
    if (headroom > 0.85f) {
      return ThermalState::FAIR;
    }
    return ThermalState::NOMINAL;
  }

  return mapped;
}

void apply_thermal_sample(AThermalStatus status, float headroom, bool headroom_valid) {
  thermal_platform_apply_thermal(
      static_cast<int>(effective_thermal_state(status, headroom, headroom_valid)),
      headroom, headroom_valid);
}

void thermal_status_callback(void* /*data*/, AThermalStatus status) {
  std::lock_guard<std::mutex> lock(g_thermal_mutex);
  if (!g_thermal_manager) {
    return;
  }
  apply_thermal_sample(status, g_last_headroom, g_headroom_valid.load());
}

bool probe_headroom_api_supported(AThermalManager* manager) {
  if (android_get_device_api_level() < __ANDROID_API_S__) {
    return false;
  }
  const float first = AThermal_getThermalHeadroom(manager, 0);
  return !std::isnan(first) && first != 0.f;
}

void poll_thermal_headroom() {
  std::lock_guard<std::mutex> lock(g_thermal_mutex);
  if (!g_thermal_manager) {
    return;
  }

  AThermalStatus status = AThermal_getCurrentThermalStatus(g_thermal_manager);
  if (status == ATHERMAL_STATUS_ERROR) {
    return;
  }

  float headroom = 0.f;
  bool headroom_valid = false;
  if (g_thermal_api_supported.load() &&
      android_get_device_api_level() >= __ANDROID_API_S__) {
    headroom = AThermal_getThermalHeadroom(g_thermal_manager, 0);
    headroom_valid = !std::isnan(headroom);
    if (headroom_valid) {
      g_last_headroom = headroom;
      g_headroom_valid.store(true);
    }
  }

  apply_thermal_sample(status, headroom, headroom_valid);
}

#endif  // __ANDROID_API__ >= __ANDROID_API_R__

// --- Battery / background still require Java APIs (no NDK equivalent) ---

BatteryLevel map_battery_percent(float pct) {
  if (pct < 0.f) {
    return BatteryLevel::unknown;
  }
  if (pct <= 5.f) {
    return BatteryLevel::critical;
  }
  if (pct <= 15.f) {
    return BatteryLevel::low;
  }
  return BatteryLevel::normal;
}

struct JniEnv {
  JavaVM* vm = nullptr;
  JNIEnv* env = nullptr;
  bool attached = false;

  explicit JniEnv(JavaVM* java_vm) : vm(java_vm) {
    if (!vm) {
      return;
    }
    const jint get_env = vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    if (get_env == JNI_EDETACHED) {
      if (vm->AttachCurrentThread(&env, nullptr) == JNI_OK) {
        attached = true;
      } else {
        env = nullptr;
      }
    }
  }

  ~JniEnv() {
    if (attached && vm) {
      vm->DetachCurrentThread();
    }
  }

  explicit operator bool() const { return env != nullptr; }
};

JavaVM* resolve_java_vm() {
  return ::gluecodium::jni::get_java_vm();
}

jobject get_application_context(JNIEnv* env) {
  jclass activity_thread = env->FindClass("android/app/ActivityThread");
  if (!activity_thread) {
    return nullptr;
  }
  jmethodID current_application = env->GetStaticMethodID(
      activity_thread, "currentApplication", "()Landroid/app/Application;");
  if (!current_application) {
    return nullptr;
  }
  return env->CallStaticObjectMethod(activity_thread, current_application);
}

void poll_battery_and_background(JNIEnv* env, jobject context) {
  if (!context) {
    return;
  }

  jclass context_class = env->GetObjectClass(context);
  jmethodID get_system_service = env->GetMethodID(
      context_class, "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;");

  jclass intent_filter_class = env->FindClass("android/content/IntentFilter");
  jmethodID intent_filter_ctor =
      env->GetMethodID(intent_filter_class, "<init>", "(Ljava/lang/String;)V");
  jstring action_battery_changed =
      env->NewStringUTF("android.intent.action.BATTERY_CHANGED");
  jobject filter = env->NewObject(intent_filter_class, intent_filter_ctor,
                                  action_battery_changed);
  jmethodID register_receiver = env->GetMethodID(
      context_class, "registerReceiver",
      "(Landroid/content/BroadcastReceiver;Landroid/content/IntentFilter;)"
      "Landroid/content/Intent;");
  jobject battery_intent =
      env->CallObjectMethod(context, register_receiver, nullptr, filter);
  env->DeleteLocalRef(action_battery_changed);
  env->DeleteLocalRef(filter);

  if (battery_intent) {
    jclass intent_class = env->GetObjectClass(battery_intent);
    jmethodID get_int_extra =
        env->GetMethodID(intent_class, "getIntExtra", "(Ljava/lang/String;I)I");
    jstring extra_level = env->NewStringUTF("level");
    jstring extra_scale = env->NewStringUTF("scale");
    const jint level =
        env->CallIntMethod(battery_intent, get_int_extra, extra_level, -1);
    const jint scale =
        env->CallIntMethod(battery_intent, get_int_extra, extra_scale, -1);
    env->DeleteLocalRef(extra_level);
    env->DeleteLocalRef(extra_scale);
    if (level >= 0 && scale > 0) {
      const float pct =
          (100.f * static_cast<float>(level)) / static_cast<float>(scale);
      thermal_platform_apply_battery(map_battery_percent(pct));
    }
    env->DeleteLocalRef(battery_intent);
  }

  jfieldID activity_service_field = env->GetStaticFieldID(
      context_class, "ACTIVITY_SERVICE", "Ljava/lang/String;");
  jstring activity_service =
      static_cast<jstring>(env->GetStaticObjectField(context_class,
                                                     activity_service_field));
  jobject activity_manager =
      env->CallObjectMethod(context, get_system_service, activity_service);
  env->DeleteLocalRef(activity_service);

  if (activity_manager && get_system_service) {
    jclass activity_manager_class = env->FindClass("android/app/ActivityManager");
    jmethodID get_processes = env->GetMethodID(activity_manager_class,
                                               "getRunningAppProcesses",
                                               "()Ljava/util/List;");
    jclass process_class = env->FindClass("android/os/Process");
    jmethodID my_pid = env->GetStaticMethodID(process_class, "myPid", "()I");
    const jint pid = env->CallStaticIntMethod(process_class, my_pid);
    jobject processes = env->CallObjectMethod(activity_manager, get_processes);
    if (processes) {
      jclass list_class = env->GetObjectClass(processes);
      jmethodID size_method = env->GetMethodID(list_class, "size", "()I");
      jmethodID get_method =
          env->GetMethodID(list_class, "get", "(I)Ljava/lang/Object;");
      const jint size = env->CallIntMethod(processes, size_method);
      for (jint i = 0; i < size; ++i) {
        jobject proc = env->CallObjectMethod(processes, get_method, i);
        if (!proc) {
          continue;
        }
        jclass proc_class = env->GetObjectClass(proc);
        jfieldID pid_field = env->GetFieldID(proc_class, "pid", "I");
        jfieldID importance_field = env->GetFieldID(proc_class, "importance", "I");
        if (env->GetIntField(proc, pid_field) == pid) {
          const jint importance = env->GetIntField(proc, importance_field);
          thermal_platform_apply_background(importance >= 400);
          env->DeleteLocalRef(proc);
          break;
        }
        env->DeleteLocalRef(proc);
      }
      env->DeleteLocalRef(processes);
    }
    env->DeleteLocalRef(activity_manager);
  }
}

void poll_platform_signals() {
  poll_thermal_headroom();

  JavaVM* vm = resolve_java_vm();
  if (!vm) {
    return;
  }
  JniEnv jni(vm);
  if (!jni) {
    return;
  }
  jobject context = get_application_context(jni.env);
  if (!context) {
    return;
  }
  poll_battery_and_background(jni.env, context);
  jni.env->DeleteLocalRef(context);
}

void release_thermal_manager() {
#if __ANDROID_API__ >= __ANDROID_API_R__
  std::lock_guard<std::mutex> lock(g_thermal_mutex);
  if (g_thermal_manager) {
    AThermal_unregisterThermalStatusListener(g_thermal_manager,
                                             thermal_status_callback, nullptr);
    AThermal_releaseManager(g_thermal_manager);
    g_thermal_manager = nullptr;
  }
#endif
  g_headroom_valid.store(false);
  g_thermal_api_supported.store(false);
}

bool acquire_thermal_manager() {
#if __ANDROID_API__ >= __ANDROID_API_R__
  if (android_get_device_api_level() < __ANDROID_API_R__) {
    return false;
  }

  AThermalManager* manager = AThermal_acquireManager();
  if (!manager) {
    return false;
  }

  g_thermal_api_supported.store(probe_headroom_api_supported(manager));

  if (AThermal_registerThermalStatusListener(manager, thermal_status_callback,
                                             nullptr) != 0) {
    AThermal_releaseManager(manager);
    return false;
  }

  g_thermal_manager = manager;
  poll_thermal_headroom();
  return true;
#else
  return false;
#endif
}

#if __ANDROID_API__ < __ANDROID_API_R__
void poll_thermal_headroom() {}
#endif

void start_monitor() {
  std::lock_guard<std::mutex> lock(g_thread_mutex);
  if (g_poll_thread.joinable()) {
    return;
  }

  g_stop.store(false);
  acquire_thermal_manager();
  poll_platform_signals();

  g_poll_thread = std::thread([]() {
    while (!g_stop.load()) {
      std::this_thread::sleep_for(kHeadroomPollInterval);
      if (g_stop.load()) {
        break;
      }
      poll_platform_signals();
    }
  });
}

}  // namespace

void thermal_platform_monitor_ensure_started() {
  std::call_once(g_start_once, []() {
    RuntimeHost::instance();
    start_monitor();
  });
}

void thermal_platform_monitor_stop() {
  g_stop.store(true);
  {
    std::lock_guard<std::mutex> lock(g_thread_mutex);
    if (g_poll_thread.joinable()) {
      g_poll_thread.join();
    }
  }
  release_thermal_manager();
}

}  // namespace edgekernel::ai::runtime

#endif  // __ANDROID__
