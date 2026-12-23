#ifndef RME_WAYPOINT_SERIALIZATION_OTBM_H_
#define RME_WAYPOINT_SERIALIZATION_OTBM_H_

#include "io/otbm/otbm_types.h"

#include <string>
#include <vector>

class Map;
class BinaryNode;
class FastOTBMNode;
class NodeFileWriteHandle;
struct MapVersion;

class WaypointSerializationOTBM {
public:
	/// Names the waypoints the editor cannot use in `left_out`.
	static void readWaypoints(Map& map, FastOTBMNode& mapNode, std::vector<std::string>& left_out);
	static OTBMWriteResult writeWaypoints(const Map& map, NodeFileWriteHandle& f, MapVersion mapVersion);
};

#endif
