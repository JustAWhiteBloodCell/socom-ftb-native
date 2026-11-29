#pragma once

#include "disc/file.h"

namespace socom::disc {

[[nodiscard]] std::expected<std::unique_ptr<Disc>, Error> openCso(File file);

}  // namespace socom::disc
