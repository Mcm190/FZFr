// Build a Windows image on a Linux development machine and execute its
// translated entry block locally using the Microsoft x64 calling convention.
#include "image.hpp"
#include <iostream>
#include <stdexcept>

int main(int argc, char** argv) try {
    if (argc != 4) throw std::runtime_error("Expected template.exe game.nup output.exe");
    ff::selfTest();
    ff::generate(argv[1], argv[2], argv[3]);
    ff::Image img;
    if (!ff::readImage(argv[3], img)) throw std::runtime_error("Missing image");
    ff::verifyImage(img);
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << std::endl;
    return 1;
}
