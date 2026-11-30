# Project proposal: MapX - Smart Navigation. Smarter Routes.

**Course:** CSE Algorithms. **Domain:** urban route optimization for Dhaka, Bangladesh.

## Problem
Given two locations in Dhaka, find good routes on the real road network: the shortest by distance, the fastest by estimated travel time under (simulated) traffic, and sensible alternatives, and show them on an interactive map.

## Objectives
1. Model the road network as a weighted directed graph (adjacency list, one-way roads, real geometry).
2. Implement Dijkstra, A* (admissible, consistent heuristic) and Bellman-Ford from scratch in C++.
3. Add a traffic-aware weight model with a provider interface; simulation first, clearly labelled.
4. Provide a REST backend and a Leaflet dashboard.
5. Evaluate the algorithms experimentally on three graph families and compare with theory.

## Scope
In: OSM data import, nearest-node snapping, local place search, shortest/fastest/alternative routes, traffic layer, algorithm comparison, tests, benchmarks, documentation.
Out (documented limitations): turn restrictions, public transport, live traffic, user accounts.

## Plan
Twelve incremental phases (architecture, build system, graph, algorithms, tests, OSM import, snapping, traffic, API, frontend, benchmarks, report), as listed in the README.

## Deliverables
Source code, tests, benchmark CSV and plots, documentation (`docs/`), final report (`report/final_report.md`), live demo.
