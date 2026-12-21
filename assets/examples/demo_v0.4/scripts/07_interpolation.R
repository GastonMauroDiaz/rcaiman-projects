# Triangulate the dense sample and blend the interpolated surface with the CIE
# model. Calculate transmitance and generate a final binarization.

source("scripts/00_header.R")

files <- dir("img_l1/", pattern = "tif", full.names = TRUE)

# Prepare interpolation
fov <- extract_fov(g)
query_directions <- fibonacci_directions(1)
query_directions <- select_directions_in_fov(query_directions, fov)
query_directions <- external_directions_from_internal(query_directions)

for (i in seq_along(files)) {
  r <- read_caim(files[i])
  r_smooth <- terra::focal(r, w = 3, fun = "mean")
  col_id <- "focal_mean"

  sky_cie <- read_caim(file.path("sky_cie/", basename(files[i])))
  sky_cie[sky_cie > terra::minmax(r)[2]] <- terra::minmax(r)[2]

  dense_points <- read_points(file.path("dense_sky_points/",
                                       gsub("tif", "csv", basename(files[i]))))
  sparse_points <- read_points(file.path("sparse_sky_points/",
                                       gsub("tif", "csv", basename(files[i]))))
  manual_points <- read_points(file.path("manual_points/",
                                      gsub("tif", "csv", basename(files[i]))))

  sky_points <- rbind(sparse_points[, 1:2], dense_points[, 1:2], manual_points)
  sky_points <- add_indices(sky_points)
  sky_points <- add_directions(sky_points, d = d)

  sky_points <- extract_dn(r_smooth, sky_points, use_window = FALSE)

  # Interpolate without blending
  interpolated <- triangulate_spherical(
    sky_points,
    query_directions,
    col_id = col_id
  )
  # interpolated <- coord_from_internal_directions(interpolated, raw_geometry)
  # plot(interpolate_planar(interpolated, "max", r,  search_radius = 10))

  # Get supplementary values for blending
  qd <- coord_from_internal_directions(query_directions, raw_geometry)
  qd <- add_indices(qd)
  qd <- extract_dn(sky_cie, qd, use_window = FALSE)

  # Interpolate and blend
  blended <- interpolate_spherical(
    interpolated,
    # sky_points,
    qd,
    col_id = col_id,
    filling_source = "above_canopy_dn",
    filling_weight = 1,
    k = 3,
    p = 1,
    search_radius = 20,
    min_dist = 1,
    rule = "all"
  )

  sky <- interpolate_planar(blended, col_id, r,  search_radius = 15)
  names(sky) <- "above_canopy_dn"

  # Compute transmitance
  ratio <- r/sky
  ratio[is.na(ratio)] <- 0
  ratio[is.infinite(ratio)] <- 0

  write_caim(sky, file.path("sky", basename(files[i])), 16)

  manual_mask <- read_bin(file.path("transmitance_mask/", basename(files[i])))
  ratio[manual_mask] <- 0

  write_caim(ratio * 10000, file.path("transmitance", basename(files[i])), 16)

}

