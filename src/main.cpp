#include <iostream>
#include <string>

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
    else if (command.substr(0, 5) == "type ") // type command checking if command exists
    {
      if (command.substr(5) == "exit" || command.substr(5) == "type" || command.substr(5) == "echo")
        std::cout << command.substr(5) << " is a shell builtin" << std::endl;
      else
        std::cout << command.substr(5) << ": not found" << std::endl;
    }
    else
      std::cout << command << ": command not found" << std::endl;
  }
}
