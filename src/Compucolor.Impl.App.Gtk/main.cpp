#include <cstdlib>
#include <exception>
#include <iostream>

#include <gtk/gtk.h>

#include <Compucolor/App/ProgramArguments.h>

#include "Program.h"

using Compucolor::Impl::App::ParseProgramArguments;
using Compucolor::Impl::App::Gtk::Program;

int main(const int argc, const char** argv) {
    try
    {
        gtk_init();

        return Program(ParseProgramArguments(argc, argv)).Run();
    }
    catch (const std::exception& exception)
    {
        std::cerr << "Error: " << exception.what() << '\n';

        return EXIT_FAILURE;
    }
}
