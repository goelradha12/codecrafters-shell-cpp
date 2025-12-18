#include <iostream>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>
#include <cstdlib>
#include <sstream>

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
      if (cmd == "exit" || cmd == "type" || cmd == "echo")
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
    else
      std::cout << command << ": command not found" << std::endl;
  }
}
