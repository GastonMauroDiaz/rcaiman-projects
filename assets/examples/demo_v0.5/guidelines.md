# Processing demo

This demo contains RAW photographs of a sampling unit consinting of four photosites
at the cardinal points. The plot center is 13 meter away from the photosites. The 
camera top was oriented to the plot center. The images were taken with an hemispherical 
system whichs specs are part of the rcaiman.registry.data package, so no instrument 
calibration is needed for this demo.

1. Open **Collection graph...** to explore the project structure. Select
   collections to inspect their connections.
2. Click **Extract** to generate the sensor TIFF and metadata sidecar from the
   photograph in `raw_files/`.
3. Open the numbered scripts in `scripts/` in R or RStudio, with the project
   folder as the working directory. Work through scripts `01` to `08` in order,
   reading the comments and running them section by section if needed.
4. Return to rcaiman-projects between steps to inspect the images, masks and
   points as they are generated. Use the collection graph to follow how the
   results relate to one another.
