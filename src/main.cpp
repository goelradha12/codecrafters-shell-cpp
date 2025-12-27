#include <iostream>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>
#include <cstdlib>
#include <sstream>
#include <algorithm>
#include <filesystem>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/wait.h>   // wait
#include <unistd.h>     // dup, dup2, close
#include <fcntl.h>      // open + O_* flags
#endif
namespace fs = std::filesystem;

struct Redirection
{
  int targetFd; // 1 or 2
  std::string filePath;
  bool append; // true for >> or 2>>
};

std::vector<std::string> splitPath(const std::string &path)
{
  std::vector<std::string> dirs;
  std::string token;
  char delimiter =
#ifdef _WIN32
      ';';
#else
      ':';
#endif

  std::stringstream ss(path);
  while (getline(ss, token, delimiter))
  {
    if (!token.empty())
      dirs.push_back(token);
  }
  return dirs;
}

bool isExecutable(const std::string &path)
{
  struct stat sb; // will contain stats about the file
  if (stat(path.c_str(), &sb) != 0)
  {
    return false; // file does not exist
  }
  if (!S_ISREG(sb.st_mode))
  {
    return false; // not a regular file
  }
  return access(path.c_str(), X_OK) == 0;
}

void differentiateCmdAndArgs(const std::string &userInput,
                             std::string &userCommand,
                             std::vector<std::string> &userArgs)
{
  userArgs.clear();
  userCommand.clear();

  std::string current;
  bool inSingleQuote = false;
  bool inDoubleQuote = false;

  for (size_t i = 0; i < userInput.size(); ++i)
  {
    char c = userInput[i];

    // Single quote toggles only if NOT inside double quotes
    if (c == '\'' && !inDoubleQuote)
    {
      inSingleQuote = !inSingleQuote;
      continue;
    }

    // Double quote toggles only if NOT inside single quotes
    if (c == '"' && !inSingleQuote)
    {
      inDoubleQuote = !inDoubleQuote;
      continue;
    }

    if (c == '\\')
    {
      // if c is a backslash '\' and is not in quotes
      // it will escape any special meaning of next character
      if (!inSingleQuote && !inDoubleQuote)
      {
        if (i + 1 < userInput.size())
          current += userInput[i + 1];
        i++;
        continue;
      }
      else if (inDoubleQuote) // if it is in double quotes, it escapes some characters
      {
        if (i + 1 < userInput.size() && (userInput[i + 1] == '"' || userInput[i + 1] == '\\'))
        {
          current += userInput[i + 1];
          i++;
          continue;
        }
      }
    }

    // Whitespace is delimiter ONLY outside both quotes
    if (std::isspace(static_cast<unsigned char>(c)) &&
        !inSingleQuote && !inDoubleQuote)
    {
      if (!current.empty())
      {
        userArgs.push_back(current);
        current.clear();
      }
    }
    else
    {
      // Literal character
      current += c;
    }
  }

  // Push final token
  if (!current.empty())
    userArgs.push_back(current);

  // Separate command and arguments
  if (!userArgs.empty())
  {
    userCommand = userArgs[0];
    userArgs.erase(userArgs.begin());
  }
}

bool extractRedirections(
    std::vector<std::string> &args,
    std::vector<Redirection> &redirs)
{
  std::vector<std::string> cleanedArgs;

  for (size_t i = 0; i < args.size(); ++i)
  {
    const std::string &tok = args[i];

    if (tok == ">" || tok == "1>" || tok == ">>" || tok == "1>>")
    {
      if (i + 1 >= args.size())
      {
        std::cerr << "syntax error near unexpected token `" << tok << "`\n";
        return false;
      }

      bool append = (tok == ">>" || tok == "1>>");
      redirs.push_back({1,
                        args[++i],
                        append});
      continue;
    }

    if (tok == "2>" || tok == "2>>")
    {
      if (i + 1 >= args.size())
      {
        std::cerr << "syntax error near unexpected token `" << tok << "`\n";
        return false;
      }

      redirs.push_back({2,
                        args[++i],
                        tok == "2>>"});
      continue;
    }

    cleanedArgs.push_back(tok);
  }

  args = std::move(cleanedArgs);
  return true;
}

#ifdef _WIN32
struct HandleBackup
{
  HANDLE stdoutHandle;
  HANDLE stderrHandle;
};

HandleBackup applyRedirectionsWindows(const std::vector<Redirection> &redirs)
{
  HandleBackup backup;
  backup.stdoutHandle = GetStdHandle(STD_OUTPUT_HANDLE);
  backup.stderrHandle = GetStdHandle(STD_ERROR_HANDLE);

  for (const auto &r : redirs)
  {
    DWORD creation = r.append ? OPEN_ALWAYS : CREATE_ALWAYS;

    HANDLE hFile = CreateFileA(
        r.filePath.c_str(),
        GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        creation,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);

    if (hFile == INVALID_HANDLE_VALUE)
    {
      std::cerr << "Cannot open file: " << r.filePath << "\n";
      break;
    }

    if (r.append)
      SetFilePointer(hFile, 0, nullptr, FILE_END);

    if (r.targetFd == 1)
      SetStdHandle(STD_OUTPUT_HANDLE, hFile);
    else if (r.targetFd == 2)
      SetStdHandle(STD_ERROR_HANDLE, hFile);
  }

  return backup;
}

void restoreRedirectionsWindows(const HandleBackup &backup)
{
  SetStdHandle(STD_OUTPUT_HANDLE, backup.stdoutHandle);
  SetStdHandle(STD_ERROR_HANDLE, backup.stderrHandle);
}

#else
struct FdBackup
{
  int stdoutFd = -1;
  int stderrFd = -1;
};

FdBackup applyRedirectionsUnix(const std::vector<Redirection> &redirs)
{
  FdBackup backup;

  backup.stdoutFd = dup(STDOUT_FILENO);
  backup.stderrFd = dup(STDERR_FILENO);

  for (const auto &r : redirs)
  {
    int flags = O_WRONLY | O_CREAT |
                (r.append ? O_APPEND : O_TRUNC);

    int fd = open(r.filePath.c_str(), flags, 0644);
    if (fd < 0)
    {
      perror(r.filePath.c_str());
      break;
    }

    dup2(fd, r.targetFd);
    close(fd);
  }

  return backup;
}

void restoreRedirectionsUnix(const FdBackup &backup)
{
  if (backup.stdoutFd != -1)
  {
    dup2(backup.stdoutFd, STDOUT_FILENO);
    close(backup.stdoutFd);
  }
  if (backup.stderrFd != -1)
  {
    dup2(backup.stderrFd, STDERR_FILENO);
    close(backup.stderrFd);
  }
}

#endif

int main()
{
  // Flush after every std::cout / std:cerr
  std::cout << std::unitbuf;
  std::cerr << std::unitbuf;

  std::vector<std::string> builtin_cmds = {"exit", "echo", "type", "pwd", "cd"};
  while (1)
  {

    std::cout << "$ ";

    std::string userInput;
    std::getline(std::cin, userInput);

    // handle single quotes in the userInput
    // differentiate command and arguments
    std::string userCommand;
    std::vector<std::string> userArgs;
    differentiateCmdAndArgs(userInput, userCommand, userArgs); // function to add required in these strings

    std::vector<Redirection> redirections;
    extractRedirections(userArgs, redirections);

    // std::cout<<userInput<< userCommand<<std::endl;
    // for(auto x: redirections)
    // std::cout<<x.append<<" "<<x.filePath<<" "<<x.targetFd<<";";

    if (userCommand == "exit") // exit userInput should terminate the terminal
      break;
    else if (userCommand == "echo") // echo userInput printing values
    {
#ifdef _WIN32
      auto backup = applyRedirectionsWindows(redirections);
#else
      auto backup = applyRedirectionsUnix(redirections);
#endif
      for (auto x : userArgs)
        std::cout << x << " ";
      std::cout << std::endl;
#ifdef _WIN32
      restoreRedirectionsWindows(backup);
#else
      restoreRedirectionsUnix(backup);
#endif
      continue;
    }
    else if (userCommand == "type")
    {
      // Builtins
      if (std::find(builtin_cmds.begin(), builtin_cmds.end(), userArgs[0]) != builtin_cmds.end())
      {
        std::cout << userArgs[0] << " is a shell builtin" << std::endl;
        continue;
      }

      const char *pathEnv = getenv("PATH");
      bool found = false;

      if (pathEnv)
      {
        std::vector<std::string> paths = splitPath(pathEnv);

        for (const std::string &dir : paths)
        {
          std::string fullPath = dir + "/" + userArgs[0];

          if (isExecutable(fullPath))
          {
            std::cout << userArgs[0] << " is " << fullPath << std::endl;
            found = true;
            break;
          }
        }
      }

      if (!found)
      {
        std::cout << userArgs[0] << ": not found" << std::endl;
      }
    }
    else if (userCommand == "pwd")
    {
      // Print path to current directory
#ifdef _WIN32
      auto backup = applyRedirectionsWindows(redirections);
      std::cout << fs::current_path().string() << std::endl;
      restoreRedirectionsWindows(backup);
#else
      auto backup = applyRedirectionsUnix(redirections);
      std::cout << fs::current_path().string() << std::endl;
      restoreRedirectionsUnix(backup);
#endif
      continue;
    }
    else if (userCommand == "cd")
    {
#ifdef _WIN32
      auto backup = applyRedirectionsWindows(redirections);
#else
      auto backup = applyRedirectionsUnix(redirections);
#endif
      std::string path;

      // Case 1: cd with no arguments → HOME
      if (userArgs.empty())
      {
        const char *home = std::getenv("HOME"); // check env here
        if (!home)
        {
          std::cerr << "cd: HOME not set\n";
        }
        path = home;
      }
      else
      {
        // Only first argument is used for cd
        path = userArgs[0];
      }

      // Case 2: ~ expansion (outside quotes only; quotes already stripped)
      if (!path.empty() && path[0] == '~')
      {
        const char *home = std::getenv("HOME");
        if (!home)
        {
          std::cerr << "cd: HOME not set\n";
        }
        path.replace(0, 1, home);
      }

      try
      {
        fs::current_path(path);
      }
      catch (const fs::filesystem_error &)
      {
        std::cout << "cd: " << path << ": No such file or directory" << std::endl;
      }
#ifdef _WIN32
      restoreRedirectionsWindows(backup);
#else
      restoreRedirectionsUnix(backup);
#endif
      continue;
    }
    else
    {
      const char *pathEnv = getenv("PATH");
      bool found = false;

      if (userCommand.empty())
        continue;

      if (pathEnv)
      {
        auto paths = splitPath(pathEnv);

        for (const auto &dir : paths)
        {
#ifdef _WIN32
          std::string fullPath = dir + "\\" + userCommand + ".exe";
#else
          std::string fullPath = dir + "/" + userCommand;
#endif

          if (!isExecutable(fullPath))
            continue;

          found = true;

#ifdef _WIN32
          // -------- Windows execution --------
          std::string cmdLine = userCommand;
          for (const auto &arg : userArgs)
            cmdLine += " " + arg;

          std::vector<char> cmdLineBuf(cmdLine.begin(), cmdLine.end());
          cmdLineBuf.push_back('\0');

          STARTUPINFOA si{};
          PROCESS_INFORMATION pi{};
          si.cb = sizeof(si);

          // Default handles
          si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
          si.hStdError = GetStdHandle(STD_ERROR_HANDLE);

          std::vector<HANDLE> openedHandles;
          bool redirFailed = false;

          // Apply redirections
          for (const auto &r : redirections)
          {
            DWORD creation = r.append ? OPEN_ALWAYS : CREATE_ALWAYS;

            HANDLE hFile = CreateFileA(
                r.filePath.c_str(),
                GENERIC_WRITE,
                FILE_SHARE_READ | FILE_SHARE_WRITE,
                nullptr,
                creation,
                FILE_ATTRIBUTE_NORMAL,
                nullptr);

            if (hFile == INVALID_HANDLE_VALUE)
            {
              std::cerr << "Cannot open file: " << r.filePath << "\n";
              redirFailed = true;
              break;
            }

            if (r.append)
              SetFilePointer(hFile, 0, nullptr, FILE_END);

            if (r.targetFd == 1)
              si.hStdOutput = hFile;
            else if (r.targetFd == 2)
              si.hStdError = hFile;

            openedHandles.push_back(hFile);
          }

          if (!redirFailed)
          {
            si.dwFlags |= STARTF_USESTDHANDLES;

            if (!CreateProcessA(
                    nullptr,
                    cmdLineBuf.data(),
                    nullptr,
                    nullptr,
                    TRUE, // inherit handles
                    0,
                    nullptr,
                    nullptr,
                    &si,
                    &pi))
            {
              std::cerr << "CreateProcess failed\n";
            }
            else
            {
              WaitForSingleObject(pi.hProcess, INFINITE);
              CloseHandle(pi.hProcess);
              CloseHandle(pi.hThread);
            }
          }

          // Cleanup
          for (HANDLE h : openedHandles)
            CloseHandle(h);

#else
          // -------- Unix execution --------
          std::vector<char *> argv;
          argv.push_back(const_cast<char *>(userCommand.c_str()));

          for (auto &arg : userArgs)
            argv.push_back(const_cast<char *>(arg.c_str()));

          argv.push_back(nullptr);

          pid_t pid = fork();
          if (pid == 0)
          {
            // ----- APPLY REDIRECTIONS -----
            for (const auto &r : redirections)
            {
              int flags = O_WRONLY | O_CREAT |
                          (r.append ? O_APPEND : O_TRUNC);

              int fd = open(r.filePath.c_str(), flags, 0644);
              if (fd < 0)
              {
                perror(r.filePath.c_str());
                _exit(1);
              }

              if (dup2(fd, r.targetFd) < 0)
              {
                perror("dup2");
                _exit(1);
              }

              close(fd);
            }

            execv(fullPath.c_str(), argv.data());
            perror("execv");
            _exit(1);
          }
          else
          {
            wait(nullptr);
          }
#endif
          break;
        }
      }

      if (!found)
        std::cout << userCommand << ": command not found\n";
    }
  }
}