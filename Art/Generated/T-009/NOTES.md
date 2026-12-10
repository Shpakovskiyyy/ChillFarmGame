# T-009 mesh notes

- **Underarms on both farmers — NOT FIXED.** The scan fused the sleeve to the torso. Triangles crossing from arm-weighted to torso-weighted vertices stretch into the flap. The test strips contained 63–66 triangles per arm on GirlFarmer and 74–78 on BeardedFarmer. Local cuts opened the silhouette from the front but exposed patch faces from oblique views. Smaller position and weight edits left visible creases. Reverted the underarm trials.
- **GirlFarmer collar — FIXED.** A disconnected 136-triangle hair island was assigned to Torso. Reassigned it to Head at the original position and weights. The brown sliver is gone on Torso alone, and the assembled collar matches the original.
- **BeardedFarmer cuffs ? FIXED.** The scan fused the inner turn-ups. Removed 156 bridge faces in the baked rest pose and welded 320 triangles into two rounded arcs shaped from the outer turn-ups. Each arc samples its cuff texture with non-degenerate UVs and uses only its own leg weights. The rims stay separate in all six views. Slight shading variation remains at the lower inside folds.

The existing skinning pass left a fifth, near-zero influence on 13 GirlFarmer vertices and 15 BeardedFarmer vertices. Both drafts trim those influences after baking the rest pose.
