# Automatically sample the sky and locate the sun disk

source("scripts/00_header.R")

files <- dir("img_l1/", pattern = "tif", full.names = TRUE)

shading_disk_use <- rep(TRUE, length(files))
shading_disk_use[c(1,3)] <- FALSE

for (i in seq_along(files)) {
  a_shading_disk_was_used <- shading_disk_use[i]
  r <- read_caim(files[i])
  bin <- read_bin(file.path("1st_bin/", basename(files[i])))
  bin <- bin & d$zenith < 85 & !is.na(d$zenith)
  m_sat <-  read_bin(file.path("saturated_pixels/", basename(files[i])))
  col_id <- "Blue"

  # Used in the following computations
  cv <- cv_image(r)
  distance <- distance_to_black(bin)

  seg <- adaptive_healpix_segmentation(
    normalize_min_max(r * bin), d,
    scale_parameter = 0,
    max_splittings = 5,
    min_size_px = 9
  )

  seg[!bin] <- 0
  write_caim(seg, file.path("coarse_seg/", basename(files[i])), 16)

  features <- compute_features(distance, seg, d, w) |> add_coord()
  features <- features[features$effective_pixel_area > 3, ]
  write_points(features, file.path("sparse_sky_points/",
                                   gsub("tif", "csv", basename(files[i]))))

  samples <- extract_dn(r, features)
  samples <- samples[!is.na(samples$Blue),]
  samples <- rem_outliers(samples, col_id,
                          cutoff_side = "left",
                          laxity = 2,
                          search_radius = 30)
  samples <- extract_dn(cv, samples, use_window = FALSE)
  samples <- samples[!is_outlier(samples$cv, cutoff_side = "right", laxity = 1), ]
  write_points(samples, file.path("sparse_sky_points/",
                                  gsub("tif", "csv", basename(files[i]))))

  # Sampling balance
  samples <- extract_dn(distance, samples, use_window = FALSE)
  result <- optimize_sampling_distance(
    samples,
    healpix_segmentation(d, 4),
    w,
    1:10,
    col_id = "distance_to_black",
    prioritize = "higher"
  )
  result$optimum
  samples <- rem_nearby_indices(
    samples,
    min_dist = result$optimum,
    space = "spherical",
    col_id = "distance_to_black",
    prioritize = "higher"
  )

  write_points(samples, file.path("sparse_sky_points/",
                                  gsub("tif", "csv", basename(files[i]))))
  
  if (a_shading_disk_was_used) {
    # Detect shading disk (use estimate_sun_angles() if you change de image for one
    # in which the shading disk was not employed)
    seg <- healpix_segmentation(d, 128)
    seg <- merge_segments(r, w, seg, scale_parameter = 100)
    features <- compute_features(r, seg, d, w)
    features <- features[features$pixel_count > 100,]
    sun_angles <- features[which.min(features$shape_complexity * features$mean),
                           c("spherical_centroid_zenith", "spherical_centroid_azimuth")]
    names(sun_angles) <- c("zenith", "azimuth")
  } else {
    sun_angles <- estimate_sun_angles(r,
                                      d,
                                      bin | m_sat,
                                      seg = healpix_segmentation(d, 32),
                                      w = w,
                                      mode = "obscured")
  }

  sun_angles <- internal_directions_from_external(sun_angles)
  sun_angles <- coord_from_internal_directions(sun_angles, raw_geometry) |>
    add_indices()

  write_points(sun_angles, file.path("sun_mark/",
                                     gsub("tif", "csv", basename(files[i]))))
}

