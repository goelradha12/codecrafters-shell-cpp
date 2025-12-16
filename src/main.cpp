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
    else if(command.substr(0,5) == "echo ")
    {
      std::cout<<command.substr(5)<<std::endl;
    }
    else
    std::cout << command << ": command not found" << std::endl;
  }
}
