#pragma once
#include "image.hpp"
#include <tiffio.h>

namespace dd::metadata {
Metadata selected(const Image& image,const ExportOptions& options);
Metadata read_exif(const unsigned char* bytes,unsigned size,int* orientation=nullptr);
std::vector<unsigned char> exif(const Metadata& metadata);
void read_tiff(TIFF* tif,Metadata& metadata);
void write_tiff(TIFF* tif,const Metadata& metadata);
} // namespace dd::metadata
