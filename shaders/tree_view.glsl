// Preserve bit zero for side/overhead alpha phase and bits 1..7 for the specimen.
uint treeView(float yaw) {
    return uint(int(round(yaw * (8.0 / 6.2831853))) & 7) << 8u;
}
