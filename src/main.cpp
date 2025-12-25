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
#include <sys/wait.h>
#include <unistd.h>
#endif
namespace fs = std::filesystem;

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

int main()
{
  // Flush after every std::cout / std:cerr
  std::cout << std::unitbuf;
  std::cerr << std::unitbuf;

  std::vector<std::string> builtin_cmds = {"exit", "echo", "type", "pwd", "cd"};
  while (1)
  {

    std::cout << "$ ";

    std::string command;
    std::getline(std::cin, command);

    if (command == "exit") // exit command should terminate the terminal
      break;
    else if (command.substr(0, 5) == "echo ") // echo command printing values
    {
      std::cout << command.substr(5) << std::endl;
    }
    else if (command.substr(0, 5) == "type ")
    {
      std::string cmd = command.substr(5);

      // Builtins
      if (std::find(builtin_cmds.begin(), builtin_cmds.end(), cmd) != builtin_cmds.end())
      {
        std::cout << cmd << " is a shell builtin" << std::endl;
        continue;
      }

      const char *pathEnv = getenv("PATH");
      bool found = false;

      if (pathEnv)
      {
        std::vector<std::string> paths = splitPath(pathEnv);

        for (const std::string &dir : paths)
        {
          std::string fullPath = dir + "/" + cmd;

          if (isExecutable(fullPath))
          {
            std::cout << cmd << " is " << fullPath << std::endl;
            found = true;
            break;
          }
        }
      }

      if (!found)
      {
        std::cout << cmd << ": not found" << std::endl;
      }
    }
    else if (command.substr(0, 4) == "pwd")
    {
      // Print path to current directory
      fs::path p = fs::current_path();
      std::cout << p.string() << std::endl;
    }
    else if (command.substr(0, 2) == "cd")
    {
      // cd funcitonality added
      std::istringstream iss(command);
      std::string cmd, path;
      iss >> cmd >> path;

      // Case 1: `cd` with no argument → HOME
      if (path.empty())
      {
        const char *home = std::getenv("HOME");
        if (!home)
        {
          std::cerr << "cd: HOME not set\n";
        }
        path = home;
      }

      // Case 2: `~` expansion
      if (path[0] == '~')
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
        // Absolute paths → used as-is
        // Relative paths → resolved against current_path()
        fs::current_path(path);
      }
      catch (const fs::filesystem_error &)
      {
        std::cout << "cd: " << path << ": No such file or directory" << std::endl;
      }
    }
    else
    {
      const char *pathEnv = getenv("PATH");
      bool found = false;

      std::istringstream iss(command);
      std::vector<std::string> tokens;
      std::string token;

      while (iss >> token)
        tokens.push_back(token);

      if (tokens.empty())
        continue;

      std::string cmd = tokens[0];

      if (pathEnv)
      {
        auto paths = splitPath(pathEnv);

        for (const auto &dir : paths)
        {
#ifdef _WIN32
          std::string fullPath = dir + "\\" + cmd + ".exe";
#else
          std::string fullPath = dir + "/" + cmd;
#endif

          if (!isExecutable(fullPath))
            continue;

          found = true;

#ifdef _WIN32
          // ---- Windows execution ----
          std::string cmdLine;
          for (const auto &s : tokens)
          {
            cmdLine += s + " ";
          }

          // Create mutable buffer
          std::vector<char> cmdLineBuf(cmdLine.begin(), cmdLine.end());
          cmdLineBuf.push_back('\0');
          STARTUPINFOA si{};
          PROCESS_INFORMATION pi{};
          si.cb = sizeof(si);

          if (!CreateProcessA(
                  nullptr,
                  cmdLineBuf.data(), // must be mutable
                  nullptr,
                  nullptr,
                  FALSE,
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

#else
          // ---- Unix execution ----
          std::vector<char *> argv;
          for (auto &s : tokens)
            argv.push_back(s.data());
          argv.push_back(nullptr);

          pid_t pid = fork();
          if (pid == 0)
          {
            execv(fullPath.c_str(), argv.data());
            perror("execv");
            exit(1);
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
        std::cout << cmd << ": command not found\n";
    }
  }
}