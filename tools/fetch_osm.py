#!/usr/bin/env python3
"""
tools/fetch_osm.py - Download and process real OpenStreetMap data for Kolkata (Jadavpur).
Outputs compact JSON to data/kolkata.json for the Qt map viewer.
"""

import argparse
import datetime
import json
import math
import pickle
import sys
import time
from pathlib import Path

import geopandas as gpd
import numpy as np
import osmnx as ox
import pandas as pd
import shapely
from shapely.geometry import Point, LineString, Polygon, MultiPolygon, MultiLineString

# 1. Print ox version immediately
print(f"OSMnx version: {ox.__version__}")

# Fallback Overpass API endpoints
OVERPASS_ENDPOINTS = [
    "https://lz4.overpass-api.de/api",
    "https://z.overpass-api.de/api",
    "https://overpass-api.de/api",
    "https://overpass.kumi.systems/api",
    "https://overpass.private.coffee/api",
]

# Coordinate reference & projection
ORIGIN_LAT = 22.4967
ORIGIN_LON = 88.3714
LON_SCALE = 111320.0 * math.cos(math.radians(ORIGIN_LAT))
LAT_SCALE = 110540.0

# Base directories
SCRIPT_DIR = Path(__file__).resolve().parent
ROOT_DIR = SCRIPT_DIR.parent
DATA_DIR = ROOT_DIR / "data"
CACHE_DIR = ROOT_DIR / "cache"

DATA_DIR.mkdir(parents=True, exist_ok=True)
CACHE_DIR.mkdir(parents=True, exist_ok=True)

# Configure osmnx settings
ox.settings.use_cache = True
ox.settings.cache_folder = str(CACHE_DIR)
ox.settings.requests_timeout = 180
ox.settings.log_console = True
ox.settings.overpass_rate_limit = False


def normalize_scalar(val, default=None):
    if val is None:
        return default
    if isinstance(val, (list, tuple, np.ndarray, pd.Series)):
        if len(val) == 0:
            return default
        val = val[0]
    if val is None:
        return default
    try:
        if pd.isna(val):
            return default
    except Exception:
        pass
    return val


def normalize_bool(val):
    val = normalize_scalar(val)
    if val is None:
        return False
    if isinstance(val, bool):
        return val
    s = str(val).lower().strip()
    return s in ("yes", "true", "1")


def normalize_int(val):
    val = normalize_scalar(val)
    if val is None:
        return None
    try:
        return int(float(val))
    except (ValueError, TypeError):
        return None


def normalize_str(val):
    val = normalize_scalar(val)
    if val is None:
        return None
    s = str(val).strip()
    return s if s else None


def normalize_float(val):
    val = normalize_scalar(val)
    if val is None:
        return None
    try:
        if isinstance(val, str):
            val = val.replace("m", "").replace("M", "").strip()
        return float(val)
    except (ValueError, TypeError):
        return None


def proj_coords(coords):
    arr = coords.copy()
    arr[:, 0] = (arr[:, 0] - ORIGIN_LON) * LON_SCALE
    arr[:, 1] = (arr[:, 1] - ORIGIN_LAT) * LAT_SCALE
    return arr


def project_geometry(geom):
    if geom is None or geom.is_empty:
        return None
    try:
        return shapely.transform(geom, proj_coords)
    except Exception:
        return None


def fetch_layer_with_fallback(layer_name, fetch_callable, cache_file, refresh=False):
    if not refresh and cache_file.exists():
        print(f"Loading cached layer '{layer_name}' from {cache_file}...")
        try:
            with open(cache_file, "rb") as f:
                return pickle.load(f)
        except Exception as e:
            print(f"Failed to read cache {cache_file} ({e}), re-fetching...")

    last_exception = None
    tried_endpoints = []

    for attempt in range(1, 4):
        print(f"\n[{layer_name}] Attempt {attempt}/3 across endpoints...")
        for endpoint in OVERPASS_ENDPOINTS:
            ox.settings.overpass_url = endpoint
            if endpoint not in tried_endpoints:
                tried_endpoints.append(endpoint)
            try:
                print(f"[{layer_name}] Trying {endpoint} (attempt {attempt}/3)...")
                result = fetch_callable()
                print(f"[{layer_name}] Succeeded on {endpoint}.")
                try:
                    with open(cache_file, "wb") as f:
                        pickle.dump(result, f)
                    print(f"[{layer_name}] Cached successfully to {cache_file}.")
                except Exception as ce:
                    print(f"Warning: Could not save cache to {cache_file}: {ce}")
                return result
            except ox._errors.InsufficientResponseError:
                print(f"[{layer_name}] No features found in response for this layer.")
                empty_gdf = gpd.GeoDataFrame()
                try:
                    with open(cache_file, "wb") as f:
                        pickle.dump(empty_gdf, f)
                except Exception:
                    pass
                return empty_gdf
            except Exception as e:
                last_exception = e
                print(f"[{layer_name}] Endpoint {endpoint} failed: {e}")

        if attempt < 3:
            sleep_time = 2 ** attempt
            print(f"[{layer_name}] All endpoints failed on attempt {attempt}. Backing off for {sleep_time}s...")
            time.sleep(sleep_time)

    print("\n" + "=" * 65)
    print(f"ERROR: Failed to download layer '{layer_name}'.")
    print(f"Endpoints tried: {', '.join(tried_endpoints)}")
    print(f"Exact exception: {type(last_exception).__name__}: {last_exception}")
    print("Hint: Overpass API servers may be overloaded or your network/VPN/firewall")
    print("      is blocking Overpass requests. Please check connectivity or try later.")
    print("      Alternatively, use --pbf <file.osm.pbf> for offline extraction.")
    print("=" * 65 + "\n")
    sys.exit(1)


def parse_polygon_rings(geom):
    """Returns list of rings [[x1, y1, ...], [hole1...]]"""
    rings = []
    if geom is None or geom.is_empty:
        return rings

    polys = geom.geoms if isinstance(geom, MultiPolygon) else [geom]
    for p in polys:
        if not isinstance(p, Polygon) or p.is_empty:
            continue
        ext_coords = [round(float(c), 1) for coord in p.exterior.coords for c in (coord[0], coord[1])]
        if len(ext_coords) >= 6:
            poly_rings = [ext_coords]
            for interior in p.interiors:
                hole_coords = [round(float(c), 1) for coord in interior.coords for c in (coord[0], coord[1])]
                if len(hole_coords) >= 6:
                    poly_rings.append(hole_coords)
            rings.append(poly_rings)
    return rings


def parse_linestring_pts(geom):
    """Returns list of flat point arrays [[x1, y1, ...], ...]"""
    lines = []
    if geom is None or geom.is_empty:
        return lines

    segments = geom.geoms if isinstance(geom, MultiLineString) else [geom]
    for seg in segments:
        if not isinstance(seg, LineString) or seg.is_empty:
            continue
        pts = [round(float(c), 1) for coord in seg.coords for c in (coord[0], coord[1])]
        if len(pts) >= 4:
            lines.append(pts)
    return lines


def run_pbf_mode(pbf_path, radius_m):
    try:
        from pyrosm import OSM
    except ImportError:
        print("Error: pyrosm is required for --pbf mode. Install with: pip install pyrosm")
        sys.exit(1)

    print(f"Reading offline PBF extract: {pbf_path}")
    osm = OSM(str(pbf_path))

    # Read driving network
    print("[pbf] Extracting driving network...")
    roads_gdf = osm.get_network(network_type="driving")

    # Read buildings
    print("[pbf] Extracting buildings...")
    buildings_gdf = osm.get_buildings()

    # Read water
    print("[pbf] Extracting water...")
    water_gdf = osm.get_data_by_custom_criteria(custom_filter={"natural": ["water"], "waterway": True})

    # Read parks
    print("[pbf] Extracting parks...")
    parks_gdf = osm.get_data_by_custom_criteria(custom_filter={"leisure": ["park"]})

    # Read railways
    print("[pbf] Extracting railways...")
    railways_gdf = osm.get_data_by_custom_criteria(custom_filter={"railway": ["rail", "light_rail", "subway", "tram", "narrow_gauge"]})

    # Read points
    print("[pbf] Extracting signals, bus stops, trees, landmarks...")
    signals_gdf = osm.get_data_by_custom_criteria(custom_filter={"highway": ["traffic_signals"]})
    bus_stops_gdf = osm.get_data_by_custom_criteria(custom_filter={"highway": ["bus_stop"]})
    trees_gdf = osm.get_data_by_custom_criteria(custom_filter={"natural": ["tree"]})
    landmarks_gdf = osm.get_data_by_custom_criteria(custom_filter={"amenity": True, "tourism": True, "railway": ["station"], "public_transport": ["station"]})

    return None, roads_gdf, buildings_gdf, water_gdf, parks_gdf, railways_gdf, signals_gdf, bus_stops_gdf, trees_gdf, landmarks_gdf


def main():
    parser = argparse.ArgumentParser(description="Fetch and package real OSM data for Kolkata.")
    parser.add_argument("--refresh", action="store_true", help="Ignore cached layers and re-download")
    parser.add_argument("--radius", type=float, default=5000.0, help="Search radius in meters (default 5000)")
    parser.add_argument("--pbf", type=str, default=None, help="Path to local OSM .pbf extract for offline mode")
    args = parser.parse_args()

    center = (ORIGIN_LAT, ORIGIN_LON)
    radius_m = float(args.radius)
    clip_circle = Point(0, 0).buffer(radius_m)

    source_type = "pbf" if args.pbf else "online"

    if args.pbf:
        pbf_file = Path(args.pbf)
        if not pbf_file.exists():
            print(f"Error: PBF file not found: {pbf_file}")
            sys.exit(1)
        G, roads_gdf, buildings_gdf, water_gdf, parks_gdf, railways_gdf, signals_gdf, bus_stops_gdf, trees_gdf, landmarks_gdf = run_pbf_mode(pbf_file, radius_m)
    else:
        # Step 1: Road network
        G = fetch_layer_with_fallback(
            "roads",
            lambda: ox.graph_from_point(center, dist=radius_m, network_type="drive", simplify=True),
            CACHE_DIR / "layer_roads.pkl",
            refresh=args.refresh,
        )

        # Step 2: Buildings
        buildings_gdf = fetch_layer_with_fallback(
            "buildings",
            lambda: ox.features_from_point(center, tags={"building": True}, dist=radius_m),
            CACHE_DIR / "layer_buildings.pkl",
            refresh=args.refresh,
        )

        # Step 3: Water (natural=water and waterway=*)
        water_gdf = fetch_layer_with_fallback(
            "water",
            lambda: ox.features_from_point(center, tags={"natural": "water", "waterway": True}, dist=radius_m),
            CACHE_DIR / "layer_water.pkl",
            refresh=args.refresh,
        )

        # Step 4: Parks (leisure=park)
        parks_gdf = fetch_layer_with_fallback(
            "parks",
            lambda: ox.features_from_point(center, tags={"leisure": "park"}, dist=radius_m),
            CACHE_DIR / "layer_parks.pkl",
            refresh=args.refresh,
        )

        # Step 5: Railways
        railways_gdf = fetch_layer_with_fallback(
            "railways",
            lambda: ox.features_from_point(
                center,
                tags={"railway": ["rail", "light_rail", "subway", "tram", "narrow_gauge"]},
                dist=radius_m,
            ),
            CACHE_DIR / "layer_railways.pkl",
            refresh=args.refresh,
        )

        # Step 6: Points (signals, bus stops, trees, landmarks)
        signals_gdf = fetch_layer_with_fallback(
            "signals",
            lambda: ox.features_from_point(center, tags={"highway": "traffic_signals"}, dist=radius_m),
            CACHE_DIR / "layer_signals.pkl",
            refresh=args.refresh,
        )

        bus_stops_gdf = fetch_layer_with_fallback(
            "bus_stops",
            lambda: ox.features_from_point(center, tags={"highway": "bus_stop"}, dist=radius_m),
            CACHE_DIR / "layer_bus_stops.pkl",
            refresh=args.refresh,
        )

        trees_gdf = fetch_layer_with_fallback(
            "trees",
            lambda: ox.features_from_point(center, tags={"natural": "tree"}, dist=radius_m),
            CACHE_DIR / "layer_trees.pkl",
            refresh=args.refresh,
        )

        landmarks_gdf = fetch_layer_with_fallback(
            "landmarks",
            lambda: ox.features_from_point(
                center,
                tags={
                    "amenity": [
                        "university",
                        "college",
                        "school",
                        "hospital",
                        "place_of_worship",
                        "police",
                        "post_office",
                        "library",
                        "townhall",
                        "courthouse",
                        "theatre",
                        "cinema",
                        "bank",
                    ],
                    "tourism": True,
                    "railway": "station",
                    "public_transport": "station",
                },
                dist=radius_m,
            ),
            CACHE_DIR / "layer_landmarks.pkl",
            refresh=args.refresh,
        )

    print("\nProcessing and converting layers...")

    # Process Graph (Nodes and Edges)
    graph_nodes = []
    graph_edges = []

    if G is not None:
        nodes_dict = {}
        for nid, ndata in G.nodes(data=True):
            nx_val = (ndata["x"] - ORIGIN_LON) * LON_SCALE
            ny_val = (ndata["y"] - ORIGIN_LAT) * LAT_SCALE
            dist = math.sqrt(nx_val * nx_val + ny_val * ny_val)
            rx, ry = round(nx_val, 1), round(ny_val, 1)
            nodes_dict[nid] = (rx, ry, dist)
            if dist <= radius_m:
                graph_nodes.append([int(nid), rx, ry])

        for u, v, k, edata in G.edges(keys=True, data=True):
            # Check geometry
            raw_geom = edata.get("geometry", None)
            if raw_geom is not None and not raw_geom.is_empty:
                proj_g = project_geometry(raw_geom)
            else:
                u_pt = nodes_dict.get(u)
                v_pt = nodes_dict.get(v)
                if u_pt and v_pt:
                    proj_g = LineString([(u_pt[0], u_pt[1]), (v_pt[0], v_pt[1])])
                else:
                    proj_g = None

            if proj_g is None or proj_g.is_empty:
                continue

            if not proj_g.intersects(clip_circle):
                continue

            lines = parse_linestring_pts(proj_g)
            if not lines:
                continue
            pts = lines[0]

            oneway_raw = edata.get("oneway")
            oneway_val = None
            if oneway_raw is not None and not pd.isna(oneway_raw):
                oneway_val = normalize_bool(oneway_raw)

            edge_obj = {
                "from": int(u),
                "to": int(v),
                "highway": normalize_str(edata.get("highway")) or "unclassified",
                "name": normalize_str(edata.get("name")),
                "oneway": oneway_val,
                "lanes": normalize_int(edata.get("lanes")),
                "maxspeed": normalize_str(edata.get("maxspeed")),
                "bridge": normalize_bool(edata.get("bridge")),
                "tunnel": normalize_bool(edata.get("tunnel")),
                "length": round(float(edata.get("length", 0.0)), 1),
                "pts": pts,
            }
            graph_edges.append(edge_obj)
    elif roads_gdf is not None:
        # PBF mode road processing
        node_id_seq = 1
        node_lookup = {}
        for idx, row in roads_gdf.iterrows():
            geom = row.geometry
            proj_g = project_geometry(geom)
            if proj_g is None or proj_g.is_empty or not proj_g.intersects(clip_circle):
                continue
            lines = parse_linestring_pts(proj_g)
            for pts in lines:
                start_pt = (pts[0], pts[1])
                end_pt = (pts[-2], pts[-1])
                if start_pt not in node_lookup:
                    node_lookup[start_pt] = node_id_seq
                    graph_nodes.append([node_id_seq, start_pt[0], start_pt[1]])
                    node_id_seq += 1
                if end_pt not in node_lookup:
                    node_lookup[end_pt] = node_id_seq
                    graph_nodes.append([node_id_seq, end_pt[0], end_pt[1]])
                    node_id_seq += 1

                oneway_raw = row.get("oneway")
                oneway_val = None if oneway_raw is None or pd.isna(oneway_raw) else normalize_bool(oneway_raw)

                edge_obj = {
                    "from": node_lookup[start_pt],
                    "to": node_lookup[end_pt],
                    "highway": normalize_str(row.get("highway")) or "unclassified",
                    "name": normalize_str(row.get("name")),
                    "oneway": oneway_val,
                    "lanes": normalize_int(row.get("lanes")),
                    "maxspeed": normalize_str(row.get("maxspeed")),
                    "bridge": normalize_bool(row.get("bridge")),
                    "tunnel": normalize_bool(row.get("tunnel")),
                    "length": round(float(proj_g.length), 1),
                    "pts": pts,
                }
                graph_edges.append(edge_obj)

    # Process Buildings
    buildings_list = []
    buildings_with_height_count = 0
    total_buildings = 0

    if buildings_gdf is not None and not buildings_gdf.empty:
        for _, row in buildings_gdf.iterrows():
            geom = row.geometry
            proj_g = project_geometry(geom)
            if proj_g is None or proj_g.is_empty or not proj_g.intersects(clip_circle):
                continue

            ring_groups = parse_polygon_rings(proj_g)
            if not ring_groups:
                continue

            bld_type = normalize_str(row.get("building")) or "yes"
            levels = normalize_float(row.get("building:levels"))
            height = normalize_float(row.get("height"))
            name = normalize_str(row.get("name"))

            has_height = (levels is not None) or (height is not None)

            for rings in ring_groups:
                total_buildings += 1
                if has_height:
                    buildings_with_height_count += 1
                buildings_list.append({
                    "building": bld_type,
                    "levels": levels,
                    "height": height,
                    "name": name,
                    "rings": rings,
                })

    # Process Water
    water_polys = []
    water_lines = []
    if water_gdf is not None and not water_gdf.empty:
        for _, row in water_gdf.iterrows():
            geom = row.geometry
            proj_g = project_geometry(geom)
            if proj_g is None or proj_g.is_empty or not proj_g.intersects(clip_circle):
                continue

            name = normalize_str(row.get("name"))
            if isinstance(proj_g, (Polygon, MultiPolygon)):
                ring_groups = parse_polygon_rings(proj_g)
                for rings in ring_groups:
                    water_polys.append({"name": name, "rings": rings})
            elif isinstance(proj_g, (LineString, MultiLineString)):
                pts_list = parse_linestring_pts(proj_g)
                kind = normalize_str(row.get("waterway")) or normalize_str(row.get("natural")) or "waterway"
                for pts in pts_list:
                    water_lines.append({"kind": kind, "name": name, "pts": pts})

    # Process Parks
    parks_list = []
    if parks_gdf is not None and not parks_gdf.empty:
        for _, row in parks_gdf.iterrows():
            geom = row.geometry
            proj_g = project_geometry(geom)
            if proj_g is None or proj_g.is_empty or not proj_g.intersects(clip_circle):
                continue

            name = normalize_str(row.get("name"))
            if isinstance(proj_g, (Polygon, MultiPolygon)):
                ring_groups = parse_polygon_rings(proj_g)
                for rings in ring_groups:
                    parks_list.append({"name": name, "rings": rings})

    # Process Railways
    railways_list = []
    if railways_gdf is not None and not railways_gdf.empty:
        for _, row in railways_gdf.iterrows():
            geom = row.geometry
            proj_g = project_geometry(geom)
            if proj_g is None or proj_g.is_empty or not proj_g.intersects(clip_circle):
                continue

            kind = normalize_str(row.get("railway")) or "rail"
            name = normalize_str(row.get("name"))
            if isinstance(proj_g, (LineString, MultiLineString)):
                for pts in parse_linestring_pts(proj_g):
                    railways_list.append({"kind": kind, "name": name, "pts": pts})

    # Helper for point features
    def extract_points(gdf, clip_circ):
        pts = []
        if gdf is None or gdf.empty:
            return pts
        for _, row in gdf.iterrows():
            geom = row.geometry
            proj_g = project_geometry(geom)
            if proj_g is None or proj_g.is_empty or not proj_g.intersects(clip_circ):
                continue
            if isinstance(proj_g, Point):
                pts.append((round(float(proj_g.x), 1), round(float(proj_g.y), 1), row))
            elif hasattr(proj_g, "centroid"):
                c = proj_g.centroid
                pts.append((round(float(c.x), 1), round(float(c.y), 1), row))
        return pts

    # Process Signals
    signals_list = []
    for x, y, _ in extract_points(signals_gdf, clip_circle):
        signals_list.append([x, y])

    # Process Bus Stops
    bus_stops_list = []
    for x, y, row in extract_points(bus_stops_gdf, clip_circle):
        bname = normalize_str(row.get("name"))
        bus_stops_list.append([x, y, bname])

    # Process Trees
    trees_list = []
    for x, y, _ in extract_points(trees_gdf, clip_circle):
        trees_list.append([x, y])

    # Process Landmarks
    landmarks_list = []
    for x, y, row in extract_points(landmarks_gdf, clip_circle):
        name = normalize_str(row.get("name"))
        if not name:
            continue
        kind = (
            normalize_str(row.get("amenity"))
            or normalize_str(row.get("tourism"))
            or normalize_str(row.get("railway"))
            or normalize_str(row.get("public_transport"))
            or "landmark"
        )
        landmarks_list.append({"x": x, "y": y, "name": name, "kind": kind})

    # Assemble output dictionary
    output_data = {
        "meta": {
            "origin_lat": ORIGIN_LAT,
            "origin_lon": ORIGIN_LON,
            "radius_m": radius_m,
            "osmnx_version": ox.__version__,
            "generated_utc": datetime.datetime.now(datetime.timezone.utc).isoformat(),
            "source": source_type,
        },
        "graph": {
            "nodes": graph_nodes,
            "edges": graph_edges,
        },
        "buildings": buildings_list,
        "water": {
            "polys": water_polys,
            "lines": water_lines,
        },
        "parks": parks_list,
        "railways": railways_list,
        "signals": signals_list,
        "bus_stops": bus_stops_list,
        "trees": trees_list,
        "landmarks": landmarks_list,
    }

    output_path = DATA_DIR / "kolkata.json"
    print(f"\nWriting compact output JSON to: {output_path}...")
    with open(output_path, "w", encoding="utf-8") as f:
        json.dump(output_data, f, separators=(",", ":"))

    file_size_mb = output_path.stat().st_size / (1024.0 * 1024.0)
    height_pct = (buildings_with_height_count / total_buildings * 100.0) if total_buildings > 0 else 0.0

    print("\n" + "=" * 65)
    print("DATASET SUMMARY:")
    print(f"  Graph Nodes:            {len(graph_nodes)}")
    print(f"  Road Edges:             {len(graph_edges)}")
    print(f"  Buildings:              {len(buildings_list)}")
    print(f"  Water Polygons:         {len(water_polys)}")
    print(f"  Water Lines:            {len(water_lines)}")
    print(f"  Parks:                  {len(parks_list)}")
    print(f"  Railways:               {len(railways_list)}")
    print(f"  Traffic Signals:        {len(signals_list)}")
    print(f"  Bus Stops:              {len(bus_stops_list)}")
    print(f"  Trees:                  {len(trees_list)}")
    print(f"  Landmarks:              {len(landmarks_list)}")
    print(f"  Output JSON size:       {file_size_mb:.2f} MB")
    print(f"  Buildings with height:  {height_pct:.2f}% (coverage is patchy as expected)")
    print("=" * 65 + "\n")


if __name__ == "__main__":
    main()
