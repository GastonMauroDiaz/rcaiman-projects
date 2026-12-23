# Use the new working binarization and use it for intensive sampling

source("scripts/00_header.R")

files <- dir("img_l1/", pattern = "tif", full.names = TRUE)

for (i in seq_along(files)) {
  r <- read_caim(files[i])

  bin <- read_bin(file.path("2nd_bin/", basename(files[i])))
  m <- read_bin(file.path("manual_mask/", basename(files[i])))
  bin <- !m & bin & !is.na(g$off_axis)

  seg <- chessboard(d, 1)
  seg[!bin] <- 0

  seg <- merge_segments(r, w, seg,
                        scale_parameter = 100,
                        boundary_weight = 0.5)


  writeRaster(seg, file.path("fine_seg/", basename(files[i])), overwrite = TRUE)


  features <- compute_features(r, seg, d, w)

  samples <- features[features$effective_pixel_area > 1 & features$pixel_count > 9,
                        c("planar_centroid_col", "planar_centroid_row")]

  samples <- round(samples)
  names(samples) <- c("col", "row")
  samples <- add_coord(samples)
  samples <- add_directions(samples, d = d)

  # Filter by distance to black
  samples <- extract_dn(distance_to_black(bin), samples, use_window = FALSE)
  samples <- samples[samples$distance_to_black > 1, ]

  write_points(samples, file.path("dense_sky_points/",
                                  gsub("tif", "csv", basename(files[i]))))

}

