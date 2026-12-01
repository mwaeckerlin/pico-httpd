#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/sendfile.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <climits>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <iostream>
#include <map>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

//====================================================== Auxiliary
typedef std::vector<std::string> string_vector;
typedef std::map<std::string, std::string> string_map;

string_vector split(const std::string &s, char delimiter = ',') {
  string_vector tokens;
  std::string token;
  std::istringstream tokenStream(s);
  while (std::getline(tokenStream, token, delimiter))
    tokens.push_back(token);
  return tokens;
}

std::string join(const string_vector &v, const std::string &delimiter = ",") {
  std::string s;
  std::string sep;
  for (const auto &e : v) {
    s += sep + e;
    sep = delimiter;
  }
  return s;
}

string_vector keys(const string_map &m) {
  string_vector v;
  for (const auto &[key, value] : m)
    v.push_back(key);
  return v;
}

std::mutex logMutex;

template <typename... Args> void log(Args... args) {
  std::ostringstream line;
  ((line << args << ' '), ...);
  line << '\n';
  std::lock_guard<std::mutex> lock(logMutex);
  std::cout << line.str() << std::flush;
}

// a request text in the log, without the control characters a terminal obeys
std::string printable(std::string s) {
  std::replace_if(s.begin(), s.end(),
                  [](unsigned char c) { return c < 0x20 || c == 0x7f; }, '?');
  return s;
}

//====================================================== Exceptions
class Exception : public std::exception {
public:
  Exception(const std::string &what) : _what(what) {}
  const char *what() const noexcept override { return _what.c_str(); }

private:
  std::string _what;
};

class SystemError : public Exception {
public:
  SystemError(const std::string &what, int error = errno)
      : Exception(what + ": " + std::strerror(error)) {}
};

class UnknownOption : public Exception {
public:
  UnknownOption(const std::string &option)
      : Exception("Unknown option: " + option +
                  "\nUse -h or --help for usage information.") {}
};

class MissingValue : public Exception {
public:
  MissingValue(const std::string &option)
      : Exception("Missing value for option: " + option +
                  "\nUse -h or --help for usage information.") {}
};

class InvalidValue : public Exception {
public:
  // source: "option --port" or "variable PORT"
  InvalidValue(const std::string &source, const std::string &value)
      : Exception("Invalid value for " + source + ": " + value +
                  "\nUse -h or --help for usage information.") {}
};

class SocketError : public SystemError {
public:
  SocketError() : SystemError("cannot open socket") {}
};

class BindError : public SystemError {
public:
  BindError(uint16_t port)
      : SystemError("cannot bind port " + std::to_string(port)) {}
};

class ListenFailed : public SystemError {
public:
  ListenFailed() : SystemError("cannot listen") {}
};

class ClientConnectionFailed : public SystemError {
public:
  ClientConnectionFailed() : SystemError("cannot accept connection") {}
};

//====================================================== ClientRequest
class ClientRequest {
public:
  // -l 0 sets no limit by the operator, the server still keeps at most 1MB
  static constexpr size_t maxHeaderLimit = 1024 * 1024;
  ClientRequest(size_t headerLimit = 0, uint32_t timeoutSec = 0)
      : _headerLimit(headerLimit ? headerLimit : maxHeaderLimit),
        _timeoutSec(timeoutSec) {}
  virtual ~ClientRequest() = default;
  virtual void handleRequest(int clientSocket, const std::string &request) = 0;
  void process(int clientSocket) {
    try {
      if (_timeoutSec) {
        timeval timeout{.tv_sec = static_cast<time_t>(_timeoutSec),
                        .tv_usec = 0};
        setsockopt(clientSocket, SOL_SOCKET, SO_SNDTIMEO, &timeout,
                   sizeof timeout);
      }
      std::string request;
      switch (receive(clientSocket, request)) {
      case Received::Complete:
        handleRequest(clientSocket, request);
        break;
      case Received::TooLarge:
        log("Response:", 431, "Request Header Fields Too Large");
        sendAll(clientSocket, "HTTP/1.1 431 Request Header Fields Too Large\r\n"
                              "Content-Length: 0\r\nConnection: close\r\n\r\n");
        break;
      case Received::Timeout:
        log("Response:", 408, "Request Timeout");
        sendAll(clientSocket, "HTTP/1.1 408 Request Timeout\r\n"
                              "Content-Length: 0\r\nConnection: close\r\n\r\n");
        break;
      case Received::Closed:
        break;
      }
    } catch (const std::exception &x) {
      log("Error:", x.what());
    }
    linger(clientSocket);
    close(clientSocket);
  }

protected:
  static bool sendAll(int clientSocket, const std::string &data) {
    for (size_t sent = 0; sent < data.size();) {
      ssize_t n = send(clientSocket, data.data() + sent, data.size() - sent, 0);
      if (n < 0 && errno == EINTR)
        continue;
      if (n <= 0)
        return false;
      sent += static_cast<size_t>(n);
    }
    return true;
  }

private:
  enum class Received { Complete, TooLarge, Timeout, Closed };

  // a close with unread bytes, such as a body or the rest of a too large
  // request, makes the kernel send a reset that can destroy the answer before
  // the client has read it; so the answer ends first and the rest is read
  // until the client closes, at most two seconds and half a second of silence
  static void linger(int clientSocket) {
    if (shutdown(clientSocket, SHUT_WR) < 0)
      return;
    char buffer[4096];
    pollfd pfd{.fd = clientSocket, .events = POLLIN, .revents = 0};
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (std::chrono::steady_clock::now() < end && poll(&pfd, 1, 500) > 0 &&
           recv(clientSocket, buffer, sizeof buffer, 0) > 0)
      ;
  }

  // reads until the empty line that ends the request header
  Received receive(int clientSocket, std::string &request) {
    constexpr size_t bufferSize = 4096;
    char buffer[bufferSize];
    pollfd pfd{.fd = clientSocket, .events = POLLIN, .revents = 0};
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(_timeoutSec);
    for (size_t searched = 0;;) {
      int timeout(-1);
      if (_timeoutSec) {
        auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
                        deadline - std::chrono::steady_clock::now())
                        .count();
        if (left <= 0)
          return Received::Timeout;
        timeout = static_cast<int>(std::min<long long>(left, INT_MAX));
      }
      int ready = poll(&pfd, 1, timeout);
      if (ready < 0 && errno == EINTR)
        continue;
      if (ready < 0)
        throw SystemError("cannot wait for request");
      if (ready == 0)
        return Received::Timeout;
      ssize_t n = recv(clientSocket, buffer, bufferSize, 0);
      if (n < 0 && errno == EINTR)
        continue;
      if (n < 0)
        return Received::Closed;
      if (n == 0) // the client has sent all it will send
        return request.empty() ? Received::Closed : Received::Complete;
      request.append(buffer, static_cast<size_t>(n));
      const size_t terminator = request.find("\r\n\r\n", searched);
      if (terminator != std::string::npos)
        return terminator + 4 > _headerLimit ? Received::TooLarge
                                             : Received::Complete;
      if (request.size() > _headerLimit)
        return Received::TooLarge;
      searched = request.size() < 3 ? 0 : request.size() - 3;
    }
  }

  size_t _headerLimit;
  uint32_t _timeoutSec;
};

//====================================================== SocketServer
class SocketServer {
public:
  SocketServer(ClientRequest &requestHandler, uint16_t port = 8080)
      : _requestHandler(requestHandler),
        _socket(socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0)), _port(port) {
    if (_socket < 0)
      throw SocketError();
    int on(1);
    setsockopt(_socket, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(_socket, reinterpret_cast<sockaddr *>(&address), sizeof address) <
        0)
      throw BindError(port);
    if (listen(_socket, SOMAXCONN) < 0)
      throw ListenFailed();
    log("listening on port:", _port);
  }
  ~SocketServer() { close(_socket); }
  void run() {
    while (true) {
      int clientSocket = accept4(_socket, nullptr, nullptr, SOCK_CLOEXEC);
      if (clientSocket < 0) {
        switch (errno) {
        case EINTR:
        case ECONNABORTED:
        case EPROTO:
        // network errors of the new connection, which accept(2) reports
        case ENETDOWN:
        case ENOPROTOOPT:
        case EHOSTDOWN:
        case ENONET:
        case EHOSTUNREACH:
        case EOPNOTSUPP:
        case ENETUNREACH:
        case EPERM:
          continue;
        case EMFILE:
        case ENFILE:
        case ENOBUFS:
        case ENOMEM:
          // no event tells when a running connection frees its resources
          log("Error:", ClientConnectionFailed().what());
          std::this_thread::sleep_for(std::chrono::milliseconds(100));
          continue;
        default:
          throw ClientConnectionFailed();
        }
      }
      try {
        std::thread(&ClientRequest::process, &_requestHandler, clientSocket)
            .detach();
      } catch (const std::system_error &x) {
        log("Error: cannot start thread:", x.what());
        close(clientSocket);
      }
    }
  }

private:
  ClientRequest &_requestHandler;
  int _socket;
  uint16_t _port;
};

//====================================================== HandleHTTP
class HandleHTTP : public ClientRequest {
public:
  HandleHTTP(const std::string &root, const std::string &envPath,
             const string_map &envVars, size_t headerLimit,
             uint32_t timeoutSec)
      : ClientRequest(headerLimit, timeoutSec),
        _rootPath(std::filesystem::canonical(root)), _envPath(envPath),
        _env(envToJson(envVars)) {}

  void handleRequest(int clientSocket,
                     const std::string &request) override try {
    std::istringstream line(request.substr(0, request.find("\r\n")));
    std::string method, target, version;
    line >> method >> target >> version;
    log("Request:", printable(method), printable(target), printable(version));
    if (target.empty() || target[0] != '/' || version.rfind("HTTP/", 0) != 0)
      return sendError(clientSocket, 400, "Bad Request");
    if (method != "GET")
      return sendError(clientSocket, 501, "Not Implemented");
    const std::string rawPath(target.substr(0, target.find_first_of("?#")));
    std::string path;
    if (!decode(rawPath, path))
      return sendError(clientSocket, 400, "Bad Request");
    if (_envPath.size() && path == _envPath)
      return sendContent(clientSocket, 200, "OK", "application/json", _env);
    sendFile(clientSocket, rawPath, path);
  } catch (const std::exception &x) {
    log("Error:", x.what());
    sendError(clientSocket, 500, "Internal Server Error");
  }

protected:
  // map of extensions and their corresponding mime types
  const string_map mimeTypes = {
      {".html", "text/html"},
      {".htm", "text/html"},
      {".css", "text/css"},
      {".js", "application/javascript"},
      {".mjs", "application/javascript"},
      {".json", "application/json"},
      {".map", "application/json"},
      {".webmanifest", "application/manifest+json"},
      {".xml", "application/xml"},
      {".txt", "text/plain"},
      {".svg", "image/svg+xml"},
      {".png", "image/png"},
      {".jpg", "image/jpeg"},
      {".jpeg", "image/jpeg"},
      {".gif", "image/gif"},
      {".webp", "image/webp"},
      {".avif", "image/avif"},
      {".ico", "image/x-icon"},
      {".woff", "font/woff"},
      {".woff2", "font/woff2"},
      {".ttf", "font/ttf"},
      {".otf", "font/otf"},
      {".wasm", "application/wasm"},
      {".pdf", "application/pdf"},
      {".mp4", "video/mp4"},
      {".webm", "video/webm"},
      {".mp3", "audio/mpeg"}
      // add more mime types here
  };

  const std::string &getMimeType(std::string fileExtension) const {
    std::transform(fileExtension.begin(), fileExtension.end(),
                   fileExtension.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    const static std::string fallback("text/plain");
    auto mimeType = mimeTypes.find(fileExtension);
    return mimeType == mimeTypes.end() ? fallback : mimeType->second;
  }

  static std::string jsonString(const std::string &s) {
    std::string json("\"");
    for (unsigned char c : s)
      if (c == '"' || c == '\\')
        json += std::string("\\") + static_cast<char>(c);
      else if (c < 0x20) {
        char escaped[7];
        std::snprintf(escaped, sizeof escaped, "\\u%04x", c);
        json += escaped;
      } else
        json += static_cast<char>(c);
    return json + '"';
  }

  static std::string envToJson(const string_map &envVars) {
    std::string content("{");
    std::string sep;
    for (const auto &[name, value] : envVars) {
      content += sep + jsonString(name) + ':' + jsonString(value);
      sep = ",";
    }
    return content + '}';
  }

  // %XX to the byte it stands for; false for a broken escape or a zero byte
  static bool decode(const std::string &encoded, std::string &decoded) {
    decoded.clear();
    for (size_t i = 0; i < encoded.size(); ++i) {
      if (encoded[i] != '%') {
        decoded += encoded[i];
        continue;
      }
      if (i + 2 >= encoded.size() ||
          !std::isxdigit(static_cast<unsigned char>(encoded[i + 1])) ||
          !std::isxdigit(static_cast<unsigned char>(encoded[i + 2])))
        return false;
      char c = static_cast<char>(std::stoi(encoded.substr(i + 1, 2), nullptr, 16));
      if (c == '\0')
        return false;
      decoded += c;
      i += 2;
    }
    return true;
  }

  bool inside(const std::filesystem::path &target) const {
    return std::mismatch(_rootPath.begin(), _rootPath.end(), target.begin(),
                         target.end())
               .first == _rootPath.end();
  }

  bool sendHead(int clientSocket, int statusCode, const std::string &statusText,
                const std::string &contentType, size_t contentLength,
                const std::string &headers = "") {
    log("Response:", statusCode, statusText);
    std::ostringstream head;
    head << "HTTP/1.1 " << statusCode << ' ' << statusText << "\r\n"
         << "Content-Type: " << contentType << "\r\n"
         << "Content-Length: " << contentLength << "\r\n"
         << headers << "Connection: close\r\n\r\n";
    return sendAll(clientSocket, head.str());
  }

  void sendContent(int clientSocket, int statusCode,
                   const std::string &statusText,
                   const std::string &contentType, const std::string &content,
                   const std::string &headers = "") {
    if (sendHead(clientSocket, statusCode, statusText, contentType,
                 content.size(), headers))
      sendAll(clientSocket, content);
  }

  void sendError(int clientSocket, int statusCode,
                 const std::string &statusText,
                 const std::string &headers = "") {
    sendContent(clientSocket, statusCode, statusText, "text/html",
                "<html><body><h1>" + std::to_string(statusCode) + ' ' +
                    statusText + "</h1></body></html>",
                headers);
  }

  void sendFile(int clientSocket, const std::string &rawPath,
                const std::string &path) {
    std::error_code error;
    const auto target = std::filesystem::weakly_canonical(
        _rootPath /
            std::filesystem::path(path.back() == '/' ? path + "index.html"
                                                     : path)
                .relative_path(),
        error);
    if (error)
      return sendError(clientSocket, 404, "File Not Found");
    if (!inside(target))
      return sendError(clientSocket, 403, "Forbidden");
    // one leading / only: a Location of //host/… sends the browser to another host
    if (path.back() != '/' && std::filesystem::is_directory(target, error))
      return sendError(
          clientSocket, 301, "Moved Permanently",
          "Location: /" +
              rawPath.substr(std::min(rawPath.find_first_not_of('/'),
                                      rawPath.size())) +
              "/\r\n");
    // O_NONBLOCK: a FIFO below the root must not hold the thread in open()
    int file = open(target.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    if (file < 0)
      return sendError(clientSocket, 404, "File Not Found");
    struct stat info;
    if (fstat(file, &info) < 0 || !S_ISREG(info.st_mode)) {
      close(file);
      return sendError(clientSocket, 404, "File Not Found");
    }
    if (sendHead(clientSocket, 200, "OK",
                 getMimeType(target.extension().string()),
                 static_cast<size_t>(info.st_size)))
      for (off_t offset = 0; offset < info.st_size;) {
        ssize_t n = sendfile(clientSocket, file, &offset,
                             static_cast<size_t>(info.st_size - offset));
        if (n < 0 && errno == EINTR)
          continue;
        if (n <= 0)
          break;
      }
    close(file);
  }

private:
  std::filesystem::path _rootPath;
  std::string _envPath;
  std::string _env;
};

//====================================================== main
template <typename T>
T number(const std::string &source, const std::string &value, T min, T max) {
  if (!value.empty() && value.find_first_not_of("0123456789") == std::string::npos)
    try {
      auto n = std::stoull(value);
      if (n >= min && n <= max)
        return static_cast<T>(n);
    } catch (const std::out_of_range &) {
    }
  throw InvalidValue(source, value);
}

// an environment variable sets the default of its option; unset or empty,
// the built-in default applies
std::string variable(const string_map &environment, const std::string &name,
                     const std::string &fallback) {
  auto it = environment.find(name);
  return it == environment.end() || it->second.empty() ? fallback : it->second;
}

// the variables that reach the browser: only the listed ones, none without a list
string_map shown(const string_map &environment,
                 const std::optional<string_vector> &listed) {
  string_map result;
  if (listed)
    for (const auto &name : *listed)
      if (auto it = environment.find(name); it != environment.end())
        result.insert(*it);
  return result;
}

int main(int argc, char *argv[], char *envp[]) try {
  string_map environment;
  for (; *envp; ++envp) {
    const std::string e(*envp);
    environment[e.substr(0, e.find('='))] = e.substr(e.find('=') + 1);
  }
  std::string root(variable(environment, "ROOT",
                            std::filesystem::current_path()));
  // an empty ENV_PREFIX switches /env off, as -p '' does
  std::string envPath(environment.count("ENV_PREFIX")
                          ? environment["ENV_PREFIX"]
                          : "/env");
  // a number from a variable is checked only when no option replaces it
  std::optional<uint16_t> portOption;
  std::optional<size_t> limitOption;
  std::optional<uint32_t> timeoutOption;
  auto port = [&]() {
    return portOption ? *portOption
                      : number<uint16_t>("variable PORT",
                                         variable(environment, "PORT", "8080"),
                                         1, UINT16_MAX);
  };
  auto headerLimit = [&]() {
    return limitOption
               ? *limitOption
               : number<size_t>("variable HEADER_LIMIT",
                                variable(environment, "HEADER_LIMIT", "0"), 0,
                                SIZE_MAX);
  };
  // poll() takes the timeout in milliseconds as int
  auto timeoutSec = [&]() {
    return timeoutOption
               ? *timeoutOption
               : number<uint32_t>("variable TIMEOUT",
                                  variable(environment, "TIMEOUT", "0"), 0,
                                  INT_MAX / 1000);
  };
  std::optional<string_vector> listed;
  if (const std::string list(variable(environment, "ENV_LIST", "")); !list.empty())
    listed = split(list);
  // the first -e replaces ENV_LIST, every further -e narrows the list
  bool listedByOption(false);
  string_vector args(argv, argv + argc);
  for (auto it(args.begin()); ++it != args.end();) {
    const std::string &option(*it);
    auto value = [&]() -> const std::string & {
      if (std::next(it) == args.end())
        throw MissingValue(option);
      return *++it;
    };
    if (option == "-h" || option == "--help") {
      std::cout << "Usage: " << argv[0] << " [OPTIONS]\n\n"
                << "  OPTIONS:\n\n"
                << "    -h, --help                print this help message\n"
                << "    --port <port>             port to listen on [PORT]\n"
                << "    -r, --root <directory>    root directory to serve "
                   "[ROOT]\n"
                << "    -p, --prefix <prefix>     path prefix to download "
                   "environment [ENV_PREFIX]\n"
                << "    -e, --env <env1,env2,...> allowed variables (default "
                   "ENV_LIST; first -e replaces it; later -e keeps common names) [ENV_LIST]\n"
                << "    -l, --limit <bytes>       max header bytes (0 uses the "
                   "1MB default; positive values set the header limit) [HEADER_LIMIT]\n"
                << "    -t, --timeout <seconds>   request timeout (0 = "
                   "unlimited) [TIMEOUT]\n"
                << "    -c, --current             print current "
                   "configuration\n\n"
                << "  The environment variable in brackets sets the default "
                   "of its option;\n"
                << "  the option wins.\n\n";
      return 0;
    } else if (option == "-c" || option == "--current") {
      std::cout << "port:   " << port() << "\n"
                << "root:   " << root << "\n"
                << "prefix: " << envPath << "\n"
                << "env:    "
                << join(keys(shown(environment, listed)), "\n        ") << "\n"
                << "limit:  " << headerLimit() << "\n"
                << "timeout: " << timeoutSec() << "\n\n";
      return 0;
    } else if (option == "--port")
      portOption = number<uint16_t>("option " + option, value(), 1, UINT16_MAX);
    else if (option == "-r" || option == "--root")
      root = value();
    else if (option == "-p" || option == "--prefix")
      envPath = value();
    else if (option == "-e" || option == "--env") {
      string_vector v(split(value()));
      if (listedByOption)
        std::erase_if(*listed, [&](const std::string &name) {
          return std::find(v.begin(), v.end(), name) == v.end();
        });
      else
        listed = v;
      listedByOption = true;
    } else if (option == "-l" || option == "--limit")
      limitOption = number<size_t>("option " + option, value(), 0, SIZE_MAX);
    else if (option == "-t" || option == "--timeout")
      timeoutOption =
          number<uint32_t>("option " + option, value(), 0, INT_MAX / 1000);
    else
      throw UnknownOption(option);
  }

  // a client that leaves while its answer is sent must not end the server
  std::signal(SIGPIPE, SIG_IGN);
  HandleHTTP clientHandler(root, envPath, shown(environment, listed),
                           headerLimit(), timeoutSec());
  SocketServer(clientHandler, port()).run();

} catch (const std::exception &x) {
  std::cerr << "Error: " << x.what() << "\n";
  return 1;
} catch (...) {
  std::cerr << "Unknown error.\n";
  return 1;
}
