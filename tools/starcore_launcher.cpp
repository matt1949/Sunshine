/**
 * @file tools/starcore_launcher.cpp
 * @brief StarCore 的 Windows 图形启动器：配置防火墙和服务，并确认主程序端口已就绪。
 */
#include <filesystem>
#include <format>
#include <string>
#include <thread>
#include <Windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>

namespace {
  namespace fs = std::filesystem;
  using namespace std::chrono_literals;

  constexpr auto SERVICE_NAME = L"SunshineService";
  constexpr auto SERVICE_DISPLAY_NAME = L"Sunshine Service";

  /**
   * @brief 显示启动失败原因，避免图形入口静默退出。
   * @param step 失败的阶段。
   * @param error Win32 错误码。
   */
  int Fail(const std::wstring &step, DWORD error) {
    const auto message = std::format(L"{}\r\n\r\nWin32 错误码：{}\r\n\r\n如需继续排查，请提供此窗口以及 C:\\Windows\\Temp\\sunshine.log。", step, error);
    MessageBoxW(nullptr, message.c_str(), L"StarCore 启动失败", MB_OK | MB_ICONERROR);
    return 1;
  }

  /**
   * @brief 判断当前进程是否具有管理员令牌。
   * @return 已提升权限时返回 true。
   */
  bool IsElevated() {
    HANDLE token;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
      return false;
    }
    TOKEN_ELEVATION elevation {};
    DWORD size;
    const auto result = GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size);
    CloseHandle(token);
    return result && elevation.TokenIsElevated;
  }

  /**
   * @brief 通过 runas 重新启动当前 EXE，避免依赖 BAT 文件关联。
   * @param executable 启动器完整路径。
   * @param working_directory StarCore 根目录。
   * @return ShellExecute 成功时返回 true。
   */
  bool RelaunchElevated(const fs::path &executable, const fs::path &working_directory) {
    const auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"runas", executable.c_str(), nullptr, working_directory.c_str(), SW_SHOWNORMAL));
    return result > 32;
  }

  /**
   * @brief 隐藏运行 netsh 并等待结果。
   * @param root StarCore 根目录。
   * @param arguments netsh 参数。
   * @return netsh 退出码，或创建进程失败的 Win32 错误码。
   */
  DWORD RunNetsh(const fs::path &root, const std::wstring &arguments) {
    WCHAR system_directory[MAX_PATH];
    if (!GetSystemDirectoryW(system_directory, _countof(system_directory))) {
      return GetLastError();
    }
    const auto netsh = fs::path(system_directory) / L"netsh.exe";
    auto command = std::format(L"\"{}\" {}", netsh.wstring(), arguments);
    STARTUPINFOW startup {sizeof(startup)};
    PROCESS_INFORMATION process {};
    if (!CreateProcessW(netsh.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, root.c_str(), &startup, &process)) {
      return GetLastError();
    }
    WaitForSingleObject(process.hProcess, 30000);
    DWORD exit_code = ERROR_GEN_FAILURE;
    GetExitCodeProcess(process.hProcess, &exit_code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return exit_code;
  }

  /**
   * @brief 为当前目录下的 sunshine.exe 配置入站防火墙规则。
   * @param root StarCore 根目录。
   * @return 成功返回 ERROR_SUCCESS。
   */
  DWORD ConfigureFirewall(const fs::path &root) {
    const auto program = (root / L"sunshine.exe").wstring();
    const auto delete_rule = std::format(L"advfirewall firewall delete rule name=\"Sunshine\" program=\"{}\"", program);
    RunNetsh(root, delete_rule);  // 旧规则不存在时忽略错误。
    for (const auto *protocol : {L"tcp", L"udp"}) {
      const auto arguments = std::format(
        L"advfirewall firewall add rule name=\"Sunshine\" dir=in action=allow protocol={} program=\"{}\" enable=yes",
        protocol,
        program
      );
      if (const auto error = RunNetsh(root, arguments); error != ERROR_SUCCESS) {
        return error;
      }
    }
    return ERROR_SUCCESS;
  }

  /**
   * @brief 等待服务进入指定状态。
   * @param service 服务句柄。
   * @param expected 期望状态。
   * @return 成功返回 ERROR_SUCCESS，超时返回 ERROR_TIMEOUT。
   */
  DWORD WaitForServiceState(SC_HANDLE service, DWORD expected) {
    for (int attempt = 0; attempt < 60; ++attempt) {
      SERVICE_STATUS status {};
      if (!QueryServiceStatus(service, &status)) {
        return GetLastError();
      }
      if (status.dwCurrentState == expected) {
        return ERROR_SUCCESS;
      }
      std::this_thread::sleep_for(500ms);
    }
    return ERROR_TIMEOUT;
  }

  /**
   * @brief 创建或更新 SunshineService，并重启以加载当前目录的程序。
   * @param root StarCore 根目录。
   * @return 成功返回 ERROR_SUCCESS。
   */
  DWORD ConfigureAndStartService(const fs::path &root) {
    SC_HANDLE manager = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT | SC_MANAGER_CREATE_SERVICE);
    if (!manager) {
      return GetLastError();
    }

    DWORD result = ERROR_SUCCESS;
    SC_HANDLE service = OpenServiceW(manager, SERVICE_NAME, SERVICE_CHANGE_CONFIG | SERVICE_START | SERVICE_STOP | SERVICE_QUERY_STATUS);
    if (!service) {
      if (const auto open_error = GetLastError(); open_error != ERROR_SERVICE_DOES_NOT_EXIST) {
        result = open_error;
      }
    }

    const auto service_binary = std::format(L"\"{}\"", (root / L"tools" / L"sunshinesvc.exe").wstring());
    if (result == ERROR_SUCCESS && !service) {
      service = CreateServiceW(
        manager,
        SERVICE_NAME,
        SERVICE_DISPLAY_NAME,
        SERVICE_CHANGE_CONFIG | SERVICE_START | SERVICE_STOP | SERVICE_QUERY_STATUS,
        SERVICE_WIN32_OWN_PROCESS,
        SERVICE_AUTO_START,
        SERVICE_ERROR_NORMAL,
        service_binary.c_str(),
        nullptr,
        nullptr,
        nullptr,
        nullptr,
        nullptr
      );
      if (!service) {
        result = GetLastError();
      }
    } else if (result == ERROR_SUCCESS && !ChangeServiceConfigW(
                                            service,
                                            SERVICE_NO_CHANGE,
                                            SERVICE_AUTO_START,
                                            SERVICE_NO_CHANGE,
                                            service_binary.c_str(),
                                            nullptr,
                                            nullptr,
                                            nullptr,
                                            nullptr,
                                            nullptr,
                                            nullptr
                                          )) {
      result = GetLastError();
    }

    if (result == ERROR_SUCCESS) {
      SERVICE_STATUS status {};
      if (!QueryServiceStatus(service, &status)) {
        result = GetLastError();
      } else if (status.dwCurrentState != SERVICE_STOPPED) {
        if (!ControlService(service, SERVICE_CONTROL_STOP, &status) && GetLastError() != ERROR_SERVICE_NOT_ACTIVE) {
          result = GetLastError();
        } else if (result == ERROR_SUCCESS) {
          result = WaitForServiceState(service, SERVICE_STOPPED);
        }
      }
    }

    if (result == ERROR_SUCCESS && !StartServiceW(service, 0, nullptr)) {
      result = GetLastError();
    }

    if (service) {
      CloseServiceHandle(service);
    }
    CloseServiceHandle(manager);
    return result;
  }

  /**
   * @brief 检测本机 StarCore Web UI 端口是否接受 TCP 连接。
   * @return 可连接时返回 true。
   */
  bool IsWebUiReady() {
    const SOCKET socket_handle = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (socket_handle == INVALID_SOCKET) {
      return false;
    }
    u_long non_blocking = 1;
    ioctlsocket(socket_handle, FIONBIO, &non_blocking);
    sockaddr_in address {};
    address.sin_family = AF_INET;
    address.sin_port = htons(47990);
    inet_pton(AF_INET, "127.0.0.1", &address.sin_addr);
    const auto connected = connect(socket_handle, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0;
    bool ready = connected;
    if (!connected && WSAGetLastError() == WSAEWOULDBLOCK) {
      fd_set writers;
      FD_ZERO(&writers);
      FD_SET(socket_handle, &writers);
      timeval timeout {0, 300000};
      if (select(0, nullptr, &writers, nullptr, &timeout) > 0) {
        int error = 0;
        int size = sizeof(error);
        ready = getsockopt(socket_handle, SOL_SOCKET, SO_ERROR, reinterpret_cast<char *>(&error), &size) == 0 && error == 0;
      }
    }
    closesocket(socket_handle);
    return ready;
  }
}  // namespace

/**
 * @brief StarCore 图形启动入口。
 * @return 启动并确认端口就绪后返回 0。
 */
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
  WCHAR module_path[MAX_PATH];
  if (!GetModuleFileNameW(nullptr, module_path, _countof(module_path))) {
    return Fail(L"无法确定 StarCore.exe 的位置。", GetLastError());
  }
  const fs::path executable = module_path;
  const auto root = executable.parent_path();

  if (!IsElevated()) {
    if (!RelaunchElevated(executable, root)) {
      return Fail(L"需要管理员权限来配置 Windows 服务和防火墙。", GetLastError());
    }
    return 0;
  }

  if (!fs::exists(root / L"sunshine.exe") || !fs::exists(root / L"tools" / L"sunshinesvc.exe")) {
    MessageBoxW(
      nullptr,
      L"请将 StarCore.exe 放在包含 sunshine.exe 和 tools\\sunshinesvc.exe 的 StarCore 根目录，不要直接在 ZIP 中运行。",
      L"StarCore 文件位置不正确",
      MB_OK | MB_ICONERROR
    );
    return 1;
  }

  if (const auto error = ConfigureFirewall(root); error != ERROR_SUCCESS) {
    return Fail(L"防火墙规则配置失败。", error);
  }
  if (const auto error = ConfigureAndStartService(root); error != ERROR_SUCCESS) {
    return Fail(L"Windows 服务配置或启动失败。", error);
  }

  WSADATA wsa {};
  if (const auto error = WSAStartup(MAKEWORD(2, 2), &wsa); error != ERROR_SUCCESS) {
    return Fail(L"无法初始化网络检测。", static_cast<DWORD>(error));
  }
  bool ready = false;
  for (int attempt = 0; attempt < 60 && !ready; ++attempt) {
    ready = IsWebUiReady();
    if (!ready) {
      std::this_thread::sleep_for(500ms);
    }
  }
  WSACleanup();
  if (!ready) {
    MessageBoxW(
      nullptr,
      L"服务已启动，但 Sunshine.exe 在 30 秒内仍未监听 47990 端口。\r\n\r\n请提供 C:\\Windows\\Temp\\sunshine.log 和 StarCore 目录下 config\\sunshine.log。",
      L"StarCore 主程序未就绪",
      MB_OK | MB_ICONERROR
    );
    return 1;
  }

  ShellExecuteW(nullptr, L"open", L"https://localhost:47990", nullptr, root.c_str(), SW_SHOWNORMAL);
  return 0;
}
