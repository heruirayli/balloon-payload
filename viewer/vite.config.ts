import { defineConfig } from "vite";
import react from "@vitejs/plugin-react";

export default defineConfig({
  plugins: [react()],
  base: "./", // Relative links, so the build works at github.io/balloon-payload/ as well as locally
  server: {
    host: "127.0.0.1", // Only reachable from this computer
  },
});
