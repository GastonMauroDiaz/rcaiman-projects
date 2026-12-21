# Fit cie sky model

source("scripts/00_header.R")

files <- dir("img_l1/", pattern = "tif", full.names = TRUE)

# general_sky_type <- c("Clear")
general_sky_type <- c("Overcast", "Partly cloudy")
optim_zenith_dn <- FALSE
parallel <- TRUE

for (i in seq_along(files)) {
  manual_mask <- read_bin(file.path("transmitance_mask/", basename(files[i])))
  r <- read_caim(files[i])

  # Import marks
  samples <- read_points(file.path("sparse_sky_points/", gsub("tif", "csv", basename(files[i]))))
  samples <- keep_coord(samples)[, 1:2] |> add_indices()
  samples <- rem_unselected(samples, !is.na(d$zenith))
  samples <- add_directions(samples, d = d)
  samples <- extract_dn(r, samples)
  sun_angles <- read_points(file.path("sun_mark/", gsub("tif", "csv", basename(files[i]))))
  sun_angles <- keep_coord(sun_angles)[, 1:2] |> add_indices()
  sun_angles <- add_directions(sun_angles, d = d)
  sun_angles <- extract_dn(r, sun_angles)

  # Sampling balance
  result <- optimize_sampling_distance(
    samples,
    healpix_segmentation(d, 4),
    w,
    3:30
  )
  result$optimum
  samples <- rem_nearby_indices(
    samples,
    min_dist = result$optimum,
    space = "spherical"
  )

  # Fit cie model
  rr <- calc_relative_radiance(samples, "Blue")
  set.seed(101)
  model <- fit_cie_model(rr, sun_angles,
                         optim_zenith_dn = optim_zenith_dn,
                         parallel = parallel,
                         general_sky_type = general_sky_type)
  print(model$attempts)

  # Sun angles optimization
  model <- optimize_sun_angles(
    model,
    method_sun = "Nelder-Mead",
    method_sky = "BFGS",
    max_iter = 6,
    tol_angle = 0.1,
    max_no_improve = 3,
    n_starts = 10,
    start_radius = 1,
    parallel = TRUE,
    max_sun_evaluations = 120
  )
  plot(model$sun_search$history$metric,
       col = as.factor(model$sun_search$history$stage),
       pch = 16,
       ylab = "metric")
  legend("topright",
         legend = unique(model$sun_search$history$stage),
         pch = 16,
         col = unique(as.factor(model$sun_search$history$stage)),
         title = "Stage")
  model$sun_search$stop_reason #end of exploration
  model$sun_search$refinements #end of refinement
  print(model$sun_search$history[which.min(model$sun_search$history$metric),])


  # Assessment and validation
  plot(model$relative_radiance$sky_points$relative_radiance,
       model$relative_radiance$sky_points$pred, pch = 16,
       xlab = "Observed relative radiance",
       ylab = "Predicted relative radiance",
       main = "Goodness of fit",
       asp = 1)
  text(model$relative_radiance$sky_points$relative_radiance,
       model$relative_radiance$sky_points$pred,
       labels = 1:nrow(model$relative_radiance$sky_points), pos = 1, col = "blue")
  abline(0, 1, col = "magenta")

  samples$error <- model$relative_radiance$sky_points$pred -
                   model$relative_radiance$sky_points$relative_radiance

  validation <- validate_cie_model(model,
                                   k = 10,
                                   method = model$method,
                                   general_sky_type = general_sky_type)
  validation$rmse
  validation$r_squared
  plot(validation$obs, validation$pred,
       xlab = "Observed relative radiance",
       ylab = "Predicted relative radiance",
       main = "k-fold cross-validation",
       asp = 1,
       pch = as.numeric(as.factor(validation$is_outlier)))
  abline(0, 1)


  # Save results
  samples$is_outlier <- validation$is_outlier

  write_points(samples, file.path("sparse_sky_points/",
                                  gsub("tif", "csv", basename(files[i]))))

  sky <- cie_image(d, model$sun_angles, model$coef) * model$relative_radiance$zenith_dn
  names(sky) <- "above_canopy_dn"
  sky[sky >= 2^16] <- 2^16 - 1

  # Fix limitations of sensor dinamic range
  sky[sky > terra::minmax(r)[2]] <- terra::minmax(r)[2]

  # Compute transmitance
  ratio <- r/sky
  ratio[is.na(ratio)] <- 0
  ratio[is.infinite(ratio)] <- 0

  ratio[manual_mask] <- 0

  write_caim(ratio * 10000, file.path("transmitance", basename(files[i])), 16)

  write_caim(sky, file.path("sky_cie", basename(files[i])), 16)
  saveRDS(model, file.path("cie_model/", gsub("tif","rds", basename(files[i]))))

}

