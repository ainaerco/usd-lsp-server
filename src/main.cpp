#include <iostream>
#include <string>

int main()
{
    std::cout << "USD LSP Server (scaffold)\n";
    std::string line;
    while (std::getline(std::cin, line))
    {
        if (line == "exit" || line == "quit")
        {
            break;
        }
    }
    return 0;
}
