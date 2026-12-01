# Generate binary masks optimiced for sky sampling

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

for (i in seq_along(files)) {
  r <- read_caim(files[i])$Cyan
  cv <- cv_image(r) # used in the following computations

  # Sky mask generation
  ## Isodata
  thr_isodata <- apply_by_direction(
    r,
    g,
    fibonacci_directions(15),
    m = !is.na(g$off_axis),
    fun = thr_isodata,
    w = w,
    fov = 60
  )
  bin_isodata <- binarize_with_thr(r, thr_isodata$v1)
  bin_isodata <- .get_best_buffered_bin(bin_isodata)
  names(bin_isodata) <- "isodata"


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

  thr_twocorner <- apply_by_direction(
    r,
    g,
    fibonacci_directions(5),
    !is.na(g$off_axis),
    fun = .fun,
    w = w,
    fov = 20
  )
  bin_twocorner <- binarize_with_thr(r, thr_twocorner$v1)
  bin_twocorner <- .get_best_buffered_bin(bin_twocorner)
  names(bin_twocorner) <- "two-corner"

  ## Nobis and Hunziker
  .fun <- function(r, m, ...) {
    r <- normalize_min_max(r) * 255
    r[!m] <- 0
    tryCatch(thr_nbhu(r,
                      support_weight = 0.1,
                      smooth_curve = FALSE), error = function(e) NA)

  }

  thr_nbhu <- apply_by_direction(
    r,
    g,
    fibonacci_directions(10),
    m = !is.na(g$off_axis),
    fun = .fun,
    w = NULL,
    fov = 40,
    method = "single_layer_image"
  )

  bin_nbhu <- binarize_with_thr(r, thr_nbhu$v1)
  bin_nbhu <- .get_best_buffered_bin(bin_nbhu)
  names(bin_nbhu) <- "nbhu"

  ## Assemble
  l <- lapply(grep("thr", ls(), value = TRUE), get)
  thr_assemble <- mean(rast(lapply(l, function(x) x$v1)), na.rm = TRUE)
  bin_assemble <- binarize_with_thr(r, thr_assemble)
  bin_assemble <- .get_best_buffered_bin(bin_assemble)
  names(bin_assemble) <- "assemble"

  ## Com
  com <- read_caim(file.path("com", basename(files[i])), rgb_names = FALSE)
  h <- build_histogram(com$red_cyan[!is.na(g$off_axis)])
  h_smooth <- smooth_histogh_smooth <- smooth_histogh_smooth <- smooth_histogram(h)
  peak <- which.max(h_smooth$counts)
  r <- normalize_min_max(
    com$red_cyan,
    thr_rosin(h_smooth, peak, tail = "left"),
    thr_rosin(h_smooth, peak, tail = "right"),
    clip = TRUE
  )
  plot(r)
  thr <- thr_nbhu(r * 255, support_weight = 1) / 255
  bin <- binarize_with_thr(r, thr)
  bin <- .get_best_buffered_bin(bin)
  names(bin) <- "color-based"


  ## Selection
  l <- lapply(grep("bin", ls(), value = TRUE), get)
  bin <- optimize_sky_mask(
    cv,
    sampling_indices,
    seg2evaluate,
    w,
    bin_list = l,
    m = !is.na(d$zenith),
    return = "mask"
  )

  write_bin(bin, path = file.path("1st_bin/", basename(files[i])))

}

