# Generate binary masks optimiced for sky sampling

source("scripts/00_header.R")

files <- dir("img_l1/", pattern = "tif", full.names = TRUE)

# Segmentation for evaluating the sky masks
seg2evaluate <- healpix_segmentation(d, 4)

# Pixels were the sky masks will be evaluated
directions <- fibonacci_directions(1/3)
directions <- select_directions_in_fov(directions, extract_fov(g))
coord <- coord_from_internal_directions(directions, raw_geometry)
sampling_indices <- indices_from_coord(coord$x, coord$y_down)
sampling_indices <- rem_unselected(sampling_indices, seg2evaluate > 0)
sampling_indices <- rem_nearby_indices(sampling_indices, 1, space = "planar")


# Helpers
.get_best_buffered_bin <- function(bin) {
  distance <- distance_to_black(bin)
  bin_list <- lapply(0:5, function(k) distance > k)
  names(bin_list) <- paste0("shrink_", 0:5)
  optimize_sky_mask(
    cv,
    sampling_indices,
    seg2evaluate,
    w,
    bin_list,
    coverage_weight = 0.5,
    return = "mask"
  )
}

was_it_taken_in_diffuse_light_conditions <- FALSE

for (i in seq_along(files)) {
  m_sat <-  read_bin(file.path("saturated_pixels/", basename(files[i])))

  r <- read_caim(files[i])
  cv <- cv_image(r) # used in the following computations

  # Sky mask generation
  
  if (was_it_taken_in_diffuse_light_conditions) {
    
    ## Two-corner
    .fun <- function(x, w) {
      tryCatch({
        h <- build_histogram(x, w, n_bins = 256)
        sigma <- 0
        repeat {
          sigma <- sigma + 1
          h <- smooth_histogram(h, sigma)
          peaks <- find_histogram_peaks(h)
          if (length(peaks) <= 2)
            break
        }
        thr_two_corner(h, peaks, diagnose = FALSE)$ts
      }, error = function(e) {
        if (length(peaks) != 2)
          return(NA)
        if (which.max(h$density[peaks]) == 1) {
          # thr <- h$mids[which.min(h$density[peaks[1]:peaks[2]])]
          tryCatch({
            h$density[1:which.min(h$density[peaks[1]:peaks[2]])] <- 0
            thr_rosin(h, peaks[1], tail = "right", diagnose = FALSE)
          }, error = function(e) NA
          )
        } else {
          # thr <- h$mids[which.min(h$density[peaks[1]:peaks[2]])]
          tryCatch({
            thr_rosin(h, peaks[2], tail = "right", diagnose = FALSE)
          }, error = function(e)
            NA)
        }
      })
    }
  
    .thr_two_corner <- apply_by_direction(
      r,
      g,
      fibonacci_directions(5),
      !is.na(g$off_axis),
      fun = .fun,
      w = w,
      fov = 20
    )
    bin <- binarize_with_thr(r, .thr_two_corner$v1) & !m_sat
    
  } else {
    ## Complementary gradients
    com <- read_caim(file.path("com", basename(files[i])), rgb_names = FALSE)
    h <- build_histogram(com$red_cyan[!is.na(g$off_axis)])
    h_smooth <- smooth_histogh_smooth <- smooth_histogh_smooth <- smooth_histogram(h)
    peak <- which.max(h_smooth$counts)
    
    r <- normalize_min_max(
      com$red_cyan,
      thr_rosin(h_smooth, peak, tail = "left", diagnose = FALSE),
      # thr_rosin(h_smooth, peak, tail = "right", diagnose = TRUE),
      clip = TRUE
    )
    thr <- thr_nbhu(r * 255, support_weight = 1) / 255
    bin <- binarize_with_thr(r, thr) & !m_sat
  }

  bin <- .get_best_buffered_bin(bin)

  write_bin(bin, path = file.path("1st_bin/", basename(files[i])))

}

