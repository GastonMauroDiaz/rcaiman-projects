# Automatically sample the sky and locate the sun disk

require(rcaiman.registry)
rm(list = ls())

# Get specs
path <- system.file("external/Nikon_Coolpix5700.FCE9_raw.yaml", package = "rcaiman")
my_entry <- read_registry_snapshot(path)
raw <- get_signature(my_entry, "raw")
cygm <- get_band_spec(raw, "cygm")
raw_geometry <- get_geometry_spec(cygm, "simple_method")
raw_radiometry <- get_radiometry_spec(raw_geometry, "photometric_sphere")

# Represent image geometry
g <- set_internal_geometry(raw$dim, raw_geometry)
d <- direction_image(g)
w <- area_weight_image(g, raw_geometry)

files <- dir("img_l0/", pattern = "tif", full.names = TRUE)

for (i in seq_along(files)) {
  r <- read_caim(files[i])$Cyan
  bin <- read_bin(file.path("1st_bin/", basename(files[i])))
  bin <- bin & d$zenith < 85

  # Used in the following computations
  cv <- cv_image(r)
  distance <- distance_to_black(bin)

  # Sampling
  seg <- beckers_segmentation(d, 2000)
  seg <- healpix_segmentation(d, 16)

  seg <- adaptive_healpix_segmentation(
    normalize_min_max(r * bin), d,
    scale_parameter = 0.05,
    max_splittings = 5,
    min_size_px = 9
  )

  seg[!bin] <- 0
  write_caim(seg, file.path("coarse_seg/", basename(files[i])), 16)

  features <- compute_features(distance, seg, d, w)
  sampling_directions <- features[features$effective_pixel_area > 1.5,
                                  c("zenith", "azimuth")]
  sampling_directions <- internal_directions_from_external(sampling_directions)
  sampling_indices <-
    coord_from_internal_directions(sampling_directions, raw_geometry) %>%
    add_indices()

  write_points(sampling_indices, file.path("sparse_sky_points/",
                                           gsub("tif", "csv", basename(files[i]))))

  samples <- extract_dn(r, sampling_indices)
  head(samples)

  samples <- rem_outliers(samples, "Cyan", cutoff_side = "left")
  samples <- extract_dn(cv, samples, use_window = FALSE)
  samples <- rem_outliers(samples, "cv", cutoff_side = "right")

  write_points(samples, file.path("sparse_sky_points/",
                                  gsub("tif", "csv", basename(files[i]))))

  # Sampling balance
  samples <- extract_dn(distance, samples)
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

  # Detect shading disk (use estimate_sun_angles() if you change de image for one
  # in which the shading disk was not employed)
  seg <- healpix_segmentation(d, 128)
  seg <- merge_segments(r, w, seg, scale_parameter = 100)
  features <- compute_features(r, seg, d, w)
  features <- features[features$pixel_count > 100,]
  sun_angles <- features[which.min(features$shape_complexity * features$mean),
                         c("spherical_centroid_zenith", "spherical_centroid_azimuth")]
  names(sun_angles) <- c("zenith", "azimuth")

  # sun_angles <- estimate_sun_angles(r,
  #                                   d,
  #                                   bin,
  #                                   seg = healpix_segmentation(d, 32),
  #                                   w = w,
  #                                   mode = "obscured")
  sun_angles <- internal_directions_from_external(sun_angles)
  sun_angles <- coord_from_internal_directions(sun_angles, raw_geometry) %>% add_indices()

  write_points(sun_angles, file.path("sun_mark/",
                                     gsub("tif", "csv", basename(files[i]))))
}

