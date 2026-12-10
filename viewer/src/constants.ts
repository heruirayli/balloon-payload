// Logging, same as the payload sketches
export const FLIGHT_ROW_INTERVAL_S = 4; // DELAY_SENSORS in balloon-payload.ino
export const MS_PER_S = 1000;
export const S_PER_MIN = 60;
export const S_PER_HOUR = 3600;

// Playback
export const PLAYBACK_SPEEDS = [1, 10, 60, 300]; // Times real time
export const DEFAULT_SPEED = 60;
export const PLAYBACK_FRAME_MS = 33; // Screen updates at most about 30 times a second while playing
export const ASCENT_RATE_WINDOW_S = 30; // Time span the ascent rate is averaged over

// Map
export const MAP_TILE_URL = "https://tile.openstreetmap.org/{z}/{x}/{y}.png";
export const MAP_ATTRIBUTION = "© OpenStreetMap contributors";
export const MAP_TILE_SIZE_PX = 256;
export const MAP_MAX_ZOOM = 19;
export const MAP_FIT_PADDING_PX = 32;
export const MAP_PAN_MS = 300; // Time to pan back to the payload when it leaves the view
export const MAP_MARKER_RADIUS_PX = 6;
export const MAP_MARKER_BORDER_PX = 2;
export const MAP_TRACK_WEIGHT_PX = 2;
export const MAP_TRAVELLED_WEIGHT_PX = 3;

// Rotation shared by the map and the 2.5D view
export const BEARING_EPSILON_DEG = 0.05; // Smaller differences count as the same bearing
export const SCALE_EPSILON = 0.002; // Log difference below which two zooms count as the same
export const EARTH_CIRCUMFERENCE_M = 40075016.686;
export const MAP_WORLD_PX = 512; // MapLibre's world width in pixels at zoom 0
export const USER_INPUT_WINDOW_MS = 600; // Map moves this soon after input count as the user's, covers zoom easing
export const HALF_TURN_DEG = 180;
export const FULL_TURN_DEG = 360;

// 2.5D scene
export const SCENE_SIZE = 100; // Scene units the track is scaled to fit
export const MIN_TRACK_EXTENT_M = 50; // Keeps a tiny track from filling the scene
export const SCENE_FIT_MARGIN = 1.3; // Room around the track when zoomed to fit
export const GRID_DIVISIONS = 10;
export const HEIGHT_SCALES = [1, 2, 5, 10]; // Height exaggeration choices in the 2.5D view
export const PCB_SIZE: [number, number, number] = [4, 0.4, 6]; // Width, thickness, length in scene units
export const DEG_TO_RAD = Math.PI / 180;
export const CAMERA_HEIGHT_SHARE = 0.8; // Camera height as a share of its distance, for the 2.5D angle
export const CAMERA_DEPTH = 2000; // Near and far clipping distance, well past the scene
export const MAX_POLAR_RAD = Math.PI / 2 - 0.05; // Stops the camera going below the ground
export const MAX_PIXEL_RATIO = 1.5; // Caps rendering resolution on high-DPI screens
export const GRID_SIZE_SHARE = 1.4; // Ground grid size as a share of the scene
export const LIGHT_AMBIENT = 0.7;
export const LIGHT_SUN = 0.9;
export const SUN_POSITION: [number, number, number] = [60, 120, 40];

// Altitude profile chart, in SVG units
export const PROFILE_WIDTH = 1000;
export const PROFILE_HEIGHT = 100;
export const PROFILE_PADDING = 8;

// Colours
export const COLOR_ACCENT = "#2563eb";
export const COLOR_TRACK = "#9ca3af";
export const COLOR_SHADOW = "#d1d5db";
export const COLOR_GRID = "#e5e7eb";
export const COLOR_PCB = "#1f6f43";
export const COLOR_MARKER_BORDER = "#ffffff";

// Number formatting
export const DECIMALS_COORD = 5;
export const DECIMALS_ONE = 1;
export const DECIMALS_TWO = 2;
export const DECIMALS_NONE = 0;
