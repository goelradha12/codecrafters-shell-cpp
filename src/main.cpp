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

    // std::cout<<userInput<< userCommand<<std::endl;
    // for(auto x: userArgs)
    // std::cout<<x<<" ;";

    if (userCommand == "exit") // exit userInput should terminate the terminal
      break;
    else if (userCommand == "echo") // echo userInput printing values
    {
      for (auto x : userArgs)
        std::cout << x << " ";
      std::cout << std::endl;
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
      fs::path p = fs::current_path();
      std::cout << p.string() << std::endl;
    }
    else if (userCommand == "cd")
    {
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

          if (!CreateProcessA(
                  nullptr,
                  cmdLineBuf.data(),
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
          // -------- Unix execution --------
          std::vector<char *> argv;
          argv.push_back(const_cast<char *>(userCommand.c_str()));

          for (auto &arg : userArgs)
            argv.push_back(const_cast<char *>(arg.c_str()));

          argv.push_back(nullptr);

          pid_t pid = fork();
          if (pid == 0)
          {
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