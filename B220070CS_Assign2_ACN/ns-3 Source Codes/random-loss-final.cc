/* Topology:
* STA1 -- WiFi -- AP1 --  Router1 -- Router2 -- AP2 -- WiFi -- STA2
*                            |          |
*                           PC1        PC2
*
* TCP variants:
*  - Wired flows (PC1 <-> PC2 path) : TcpHighSpeed 
*  - Wireless flows (STA1 <-> STA2) : TcpWestwoodPlus (per-node override on STA1 & STA2)
*
* Produces FlowMonitor output and NetAnim XML: random-loss-model.xml
*/

#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/point-to-point-module.h"
#include "ns3/mobility-module.h"
#include "ns3/yans-wifi-helper.h"
#include "ns3/wifi-helper.h"
#include "ns3/ssid.h"
#include "ns3/applications-module.h"
#include "ns3/flow-monitor-module.h"
#include "ns3/netanim-module.h"
#include "ns3/wifi-net-device.h"
#include <string>
#include <fstream>
#include <iomanip>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE ("TwoRoutersWithPcsTcpVariants");

// Helper function to map IPv4 addresses to names of nodes
std::map<Ipv4Address, std::string> BuildIpToNameMap (const std::map<Ptr<Node>, std::string> &nodeNames)
{
	std::map<Ipv4Address, std::string> ipToName;

	for (auto const &entry : nodeNames)
	{
		Ptr<Node> node = entry.first;
		std::string name = entry.second;
		Ptr<Ipv4> ipv4 = node->GetObject<Ipv4>();

		for (uint32_t i = 0; i < ipv4->GetNInterfaces(); ++i)
		{
			for (uint32_t j = 0; j < ipv4->GetNAddresses(i); ++j)
			{
				Ipv4Address addr = ipv4->GetAddress(i, j).GetLocal();
				if (addr != Ipv4Address("127.0.0.1"))
				{
					ipToName[addr] = name;
				}
			}
		}
	}

	return ipToName;
}

// File that records the TCP congestion window changes
static std::ofstream cwndFile("cwnd-random-loss.txt");

// Callback function to record whenever TCP congestion window changes
static void CwndChange (uint32_t oldCwnd, uint32_t newCwnd)
{
	double time = Simulator::Now().GetSeconds();
	cwndFile << time << "\t" << newCwnd << std::endl;
}

int main (int argc, char *argv[])
{
	double simTime = 120.0;      // Simulation time set as 120 seconds
	bool verbose = false;

	CommandLine cmd;
	cmd.AddValue ("simTime", "Simulation time in seconds", simTime);
	cmd.AddValue ("verbose", "Enable logging", verbose);

	if (verbose)
	{
		LogComponentEnable ("BulkSendApplication", LOG_LEVEL_INFO);
		LogComponentEnable ("PacketSink", LOG_LEVEL_INFO);
	}

	// ---------------- Creating nodes ----------------
	NodeContainer leftWifi;   // STA1, AP1
	leftWifi.Create (2);      // 0: STA1, 1: AP1

	NodeContainer coreRouters; // Router1, Router2
	coreRouters.Create (2);    // 0: Router1, 1: Router2

	NodeContainer rightWifi;  // AP2, STA2
	rightWifi.Create (2);     // 0: AP2, 1: STA2

	NodeContainer pc1Node; pc1Node.Create (1);
	NodeContainer pc2Node; pc2Node.Create (1);

	Ptr<Node> sta1    = leftWifi.Get (0);
	Ptr<Node> ap1     = leftWifi.Get (1);
	Ptr<Node> router1 = coreRouters.Get (0);
	Ptr<Node> router2 = coreRouters.Get (1);
	Ptr<Node> ap2     = rightWifi.Get (0);
	Ptr<Node> sta2    = rightWifi.Get (1);
	Ptr<Node> pc1     = pc1Node.Get (0);
	Ptr<Node> pc2     = pc2Node.Get (0);

	// ---------------- Configuring TCP variants ----------------
	// Set global default to TcpHighSpeed (for wired flows)
	Config::SetDefault ("ns3::TcpL4Protocol::SocketType",
																	TypeIdValue (TcpHighSpeed::GetTypeId ()));
	std::cout << "Global default TCP set to TcpHighSpeed for wired flows.\n";

	// After nodes are created, overriding the wireless end-hosts to use TcpWestwoodPlus
		// If not found, falls back to default versions
	TypeId westwoodTid;
	std::string westwoodName = "ns3::TcpWestwoodPlus";

	if (TypeId::LookupByNameFailSafe (westwoodName, &westwoodTid))
	{
		// Found
	}
	else
	{
		// Fallback: try TcpWestwood, present in older versions
		westwoodName = "ns3::TcpWestwood";
		if (!TypeId::LookupByNameFailSafe (westwoodName, &westwoodTid))
		{
				// Neither found; print warning and continue with default (NewReno)
				std::cout << "WARNING: Neither ns3::TcpWestwoodPlus nor ns3::TcpWestwood found in this ns-3 build.\n";
				std::cout << "Wireless flows will also use TcpNewReno. To use WestwoodPlus, ensure the TCP Westwood module\n";
				std::cout << "is enabled in your ns-3 build and adjust the type name if necessary.\n";
		}
	}

	// If Westwood type found, setting it on STA1 and STA2 (wireless endpoints)
	if (westwoodTid != TypeId ())
	{
		std::ostringstream path1, path2;
		path1 << "/NodeList/" << sta1->GetId () << "/$ns3::TcpL4Protocol/SocketType";
		path2 << "/NodeList/" << sta2->GetId () << "/$ns3::TcpL4Protocol/SocketType";
		Config::Set (path1.str (), TypeIdValue (westwoodTid));
		Config::Set (path2.str (), TypeIdValue (westwoodTid));
		std::cout << "Set TCPWestwoodPlus for wireless flows.\n";
	}
	else
	{
		std::cout << "Westwood not configured — using default TcpNewReno everywhere.\n";
	}

	// ---------------- P2P backbone ----------------
	PointToPointHelper p2p;
	p2p.SetDeviceAttribute ("DataRate", StringValue ("10Mbps"));
	p2p.SetChannelAttribute ("Delay", StringValue ("5ms"));

	// AP1 <-> Router1
	NodeContainer ap1_r1 (ap1, router1);
	NetDeviceContainer d_ap1_r1 = p2p.Install (ap1_r1);

	// Router1 <-> Router2
	NodeContainer r1_r2 (router1, router2);
	NetDeviceContainer d_r1_r2 = p2p.Install (r1_r2);

	// Router2 <-> AP2
	NodeContainer r2_ap2 (router2, ap2);
	NetDeviceContainer d_r2_ap2 = p2p.Install (r2_ap2);

	// Router1 <-> PC1
	NodeContainer r1_pc1 (router1, pc1);
	NetDeviceContainer d_r1_pc1 = p2p.Install (r1_pc1);

	// Router2 <-> PC2
	NodeContainer r2_pc2 (router2, pc2);
	NetDeviceContainer d_r2_pc2 = p2p.Install (r2_pc2);

	// ---------------- WiFi left (STA1 <-> AP1) ----------------
	YansWifiChannelHelper channelLeft = YansWifiChannelHelper::Default ();
	YansWifiPhyHelper phyLeft;

	// --------------------- Adding Loss Model ---------------------
	// 5% (0.05) random packet loss to all devices (STA1 and AP1) created by this phyLeft helper
	Ptr<RateErrorModel> remLeft = CreateObject<RateErrorModel> ();
	remLeft->SetAttribute ("ErrorUnit", StringValue ("ERROR_UNIT_PACKET")); // Set loss unit to packets
	remLeft->SetAttribute ("ErrorRate", DoubleValue (0.05));                // Set loss rate to 5%
	phyLeft.Set("PostReceptionErrorModel", PointerValue (remLeft));         // Attach to PHY

	phyLeft.SetChannel (channelLeft.Create ());

	WifiHelper wifiLeft;
	wifiLeft.SetStandard (WIFI_STANDARD_80211g);
	WifiMacHelper macLeft;
	Ssid ssidLeft ("left-ssid");

	macLeft.SetType ("ns3::StaWifiMac",
																	"Ssid", SsidValue (ssidLeft),
																	"ActiveProbing", BooleanValue (false));
	NetDeviceContainer dev_sta1 = wifiLeft.Install (phyLeft, macLeft, NodeContainer (sta1));

	macLeft.SetType ("ns3::ApWifiMac",
																	"Ssid", SsidValue (ssidLeft));
	NetDeviceContainer dev_ap1 = wifiLeft.Install (phyLeft, macLeft, NodeContainer (ap1));

	// ---------------- WiFi right (AP2 <-> STA2) ----------------
	YansWifiChannelHelper channelRight = YansWifiChannelHelper::Default ();
	YansWifiPhyHelper phyRight;

	// --- Addeing Loss Model ---
	Ptr<RateErrorModel> remRight = CreateObject<RateErrorModel> ();
	remRight->SetAttribute ("ErrorUnit", StringValue ("ERROR_UNIT_PACKET"));
	remRight->SetAttribute ("ErrorRate", DoubleValue (0.05));
	phyRight.Set ("PostReceptionErrorModel", PointerValue (remRight)); 

	phyRight.SetChannel (channelRight.Create ());

	WifiHelper wifiRight;
	wifiRight.SetStandard (WIFI_STANDARD_80211g);
	WifiMacHelper macRight;
	Ssid ssidRight ("right-ssid");

	macRight.SetType ("ns3::StaWifiMac",
																					"Ssid", SsidValue (ssidRight),
																					"ActiveProbing", BooleanValue (false));
	NetDeviceContainer dev_sta2 = wifiRight.Install (phyRight, macRight, NodeContainer (sta2));

	macRight.SetType ("ns3::ApWifiMac",
																					"Ssid", SsidValue (ssidRight));
	NetDeviceContainer dev_ap2 = wifiRight.Install (phyRight, macRight, NodeContainer (ap2));


	std::cout << "Simulated 5% random packet loss active between STA1<->AP1 and STA2<->AP2.\n";


	// ---------------- Mobility (for NetAnim) ----------------
	MobilityHelper mob;
	Ptr<ListPositionAllocator> posAlloc = CreateObject<ListPositionAllocator> ();
	
	posAlloc->Add (Vector (0.0, 5.0, 0.0));  // STA1
	posAlloc->Add (Vector (0.0, 0.0, 0.0));  // AP1
	posAlloc->Add (Vector (10.0, 0.0, 0.0)); // Router1
	posAlloc->Add (Vector (20.0, 0.0, 0.0)); // Router2
	posAlloc->Add (Vector (30.0, 0.0, 0.0)); // AP2
	posAlloc->Add (Vector (30.0, 5.0, 0.0)); // STA2
	posAlloc->Add (Vector (10.0, -5.0, 0.0)); // PC1
	posAlloc->Add (Vector (20.0, -5.0, 0.0)); // PC2

	mob.SetPositionAllocator (posAlloc);
	mob.SetMobilityModel ("ns3::ConstantPositionMobilityModel");

	NodeContainer allNodes;
	allNodes.Add (sta1);
	allNodes.Add (ap1);
	allNodes.Add (router1);
	allNodes.Add (router2);
	allNodes.Add (ap2);
	allNodes.Add (sta2);
	allNodes.Add (pc1);
	allNodes.Add (pc2);
	mob.Install (allNodes);

	// ---------------- Internet stack + addresses ----------------
	InternetStackHelper stack;
	stack.InstallAll ();

	Ipv4AddressHelper address;

	// ap1 <-> router1: 10.1.1.0/24
	address.SetBase ("10.1.1.0", "255.255.255.0");
	Ipv4InterfaceContainer if_ap1_r1 = address.Assign (d_ap1_r1);

	// router1 <-> router2: 10.1.2.0/24
	address.SetBase ("10.1.2.0", "255.255.255.0");
	Ipv4InterfaceContainer if_r1_r2 = address.Assign (d_r1_r2);

	// router2 <-> ap2: 10.1.3.0/24
	address.SetBase ("10.1.3.0", "255.255.255.0");
	Ipv4InterfaceContainer if_r2_ap2 = address.Assign (d_r2_ap2);

	// router1 <-> pc1: 10.1.4.0/24
	address.SetBase ("10.1.4.0", "255.255.255.0");
	Ipv4InterfaceContainer if_r1_pc1 = address.Assign (d_r1_pc1);

	// router2 <-> pc2: 10.1.5.0/24
	address.SetBase ("10.1.5.0", "255.255.255.0");
	Ipv4InterfaceContainer if_r2_pc2 = address.Assign (d_r2_pc2);

	// left WiFi 192.168.1.0/24 (STA1, AP1)
	address.SetBase ("192.168.1.0", "255.255.255.0");
	Ipv4InterfaceContainer if_sta1 = address.Assign (dev_sta1);
	Ipv4InterfaceContainer if_ap1   = address.Assign (dev_ap1);

	// right WiFi 192.168.2.0/24 (AP2, STA2)
	address.SetBase ("192.168.2.0", "255.255.255.0");
	Ipv4InterfaceContainer if_ap2 = address.Assign (dev_ap2);
	Ipv4InterfaceContainer if_sta2 = address.Assign (dev_sta2);

	std::map<Ptr<Node>, std::string> nodeNames;
	nodeNames[sta1]    = "STA1";
	nodeNames[ap1]     = "AP1";
	nodeNames[router1] = "Router1";
	nodeNames[router2] = "Router2";
	nodeNames[ap2]     = "AP2";
	nodeNames[sta2]    = "STA2";
	nodeNames[pc1]     = "PC1";
	nodeNames[pc2]     = "PC2";

	std::map<Ipv4Address, std::string> ipToName = BuildIpToNameMap(nodeNames);

	// --------- Populating routing table ---------
	Ipv4GlobalRoutingHelper::PopulateRoutingTables ();

	// ---------------- Output flows ----------------
	std::vector<std::tuple<uint16_t, Ptr<Node>, Address, std::string, std::string>> flowDefs;
	uint16_t portBase = 8080;

	// Flow A: STA1 -> STA2 (wireless path)
	{
		uint16_t port = portBase++;
		Address sinkAddr (InetSocketAddress (if_sta2.GetAddress (0), port));
		PacketSinkHelper sinkHelper ("ns3::TcpSocketFactory", InetSocketAddress (Ipv4Address::GetAny (), port));
		ApplicationContainer sinkApp = sinkHelper.Install (sta2);
		sinkApp.Start (Seconds (0.1));
		sinkApp.Stop (Seconds (simTime + 1.0));

		BulkSendHelper src ("ns3::TcpSocketFactory", sinkAddr);
		src.SetAttribute ("SendSize", UintegerValue (1024));
		src.SetAttribute ("MaxBytes", UintegerValue (0));
		ApplicationContainer srcApp = src.Install (sta1);
		srcApp.Start (Seconds (1.0));
		srcApp.Stop (Seconds (simTime));
		flowDefs.push_back({port, sta1, sinkAddr, "STA1", "STA2"});
	}

	ApplicationContainer srcAppB; 

	// Flow B: PC1 -> PC2 (wired path)
	{
		uint16_t port = portBase++;
		Ipv4Address pc2Addr = if_r2_pc2.GetAddress (1);
		Address sinkAddr (InetSocketAddress (pc2Addr, port));
		PacketSinkHelper sinkHelper ("ns3::TcpSocketFactory", InetSocketAddress (Ipv4Address::GetAny (), port));
		ApplicationContainer sinkApp = sinkHelper.Install (pc2);
		sinkApp.Start (Seconds (0.1));
		sinkApp.Stop (Seconds (simTime + 1.0));

		BulkSendHelper srcB ("ns3::TcpSocketFactory", sinkAddr);
		srcB.SetAttribute ("SendSize", UintegerValue (1024));
		srcB.SetAttribute ("MaxBytes", UintegerValue (0));
		srcAppB = srcB.Install (pc1);
		srcAppB.Start (Seconds (2.0));
		srcAppB.Stop (Seconds (simTime));
		flowDefs.push_back({port, pc1, sinkAddr, "PC1", "PC2"});
	}

	// --- STA1 -> AP1: WiFi local flow ---
	{
		uint16_t port = portBase++;
		Address sinkAddr (InetSocketAddress (if_ap1.GetAddress (0), port));
		PacketSinkHelper sinkHelper ("ns3::TcpSocketFactory", InetSocketAddress (Ipv4Address::GetAny (), port));
		ApplicationContainer sinkApp = sinkHelper.Install (ap1);
		sinkApp.Start (Seconds (0.1));
		sinkApp.Stop (Seconds (simTime + 1.0));

		BulkSendHelper src ("ns3::TcpSocketFactory", sinkAddr);
		src.SetAttribute ("SendSize", UintegerValue (1024));
		src.SetAttribute ("MaxBytes", UintegerValue (0));
		ApplicationContainer srcApp = src.Install (sta1);
		srcApp.Start (Seconds (3.0));
		srcApp.Stop (Seconds (simTime));
		flowDefs.push_back({port, sta1, sinkAddr, "STA1", "AP1"});
	}

	// --- AP2 -> STA2: WiFi local flow ---
	{
		uint16_t port = portBase++;
		Address sinkAddr (InetSocketAddress (if_sta2.GetAddress (0), port));
		PacketSinkHelper sinkHelper ("ns3::TcpSocketFactory", InetSocketAddress (Ipv4Address::GetAny (), port));
		ApplicationContainer sinkApp = sinkHelper.Install (sta2);
		sinkApp.Start (Seconds (0.1));
		sinkApp.Stop (Seconds (simTime + 1.0));

		BulkSendHelper src ("ns3::TcpSocketFactory", sinkAddr);
		src.SetAttribute ("SendSize", UintegerValue (1024));
		src.SetAttribute ("MaxBytes", UintegerValue (0));
		ApplicationContainer srcApp = src.Install (ap2);
		srcApp.Start (Seconds (3.0));
		srcApp.Stop (Seconds (simTime));
		flowDefs.push_back({port, ap2, sinkAddr, "AP2", "STA2"});
	}

	// ---------------- FlowMonitor ----------------
	FlowMonitorHelper flowmon;
	Ptr<FlowMonitor> monitor = flowmon.InstallAll ();

	// ---------------- NetAnim ----------------
	AnimationInterface anim ("random-loss-model.xml");
	anim.SetConstantPosition(pc1, 10, 20);
	anim.SetConstantPosition(router1, 30, 20);
	anim.SetConstantPosition(router2, 80, 20);
	anim.SetConstantPosition(pc2, 100, 20);
	anim.SetConstantPosition(ap1, 30, 50);
	anim.SetConstantPosition(ap2, 80, 50);
	anim.SetConstantPosition(sta1, 30, 80);
	anim.SetConstantPosition(sta2, 80, 80);
	anim.EnablePacketMetadata (false);
	anim.SetMaxPktsPerTraceFile(10000000000);
	anim.UpdateNodeDescription (sta1, "Wireless STA1");
	anim.UpdateNodeDescription (ap1,  "AP1");
	anim.UpdateNodeDescription (router1, "R1");
	anim.UpdateNodeDescription (router2, "R2");
	anim.UpdateNodeDescription (ap2,  "AP2");
	anim.UpdateNodeDescription (sta2, "Wireless STA2");
	anim.UpdateNodeDescription (pc1,  "Wired PC1");
	anim.UpdateNodeDescription (pc2,  "Wired PC2");

	Simulator::Stop (Seconds (simTime + 1.0));

	Simulator::Schedule(Seconds(3.0), [=]() {
	Ptr<Application> app = srcAppB.Get(0);
	Ptr<BulkSendApplication> bulkApp = DynamicCast<BulkSendApplication>(app);
	Ptr<Socket> socket = bulkApp->GetSocket();
	if (socket)
	{
	socket->TraceConnectWithoutContext("CongestionWindow", MakeCallback(&CwndChange));
	std::cout << "Attached cwnd trace to PC1->PC2 TCP socket at " 
													<< Simulator::Now().GetSeconds() << "s\n";
	}
	else
	{
	std::cout << "Could not get socket from BulkSendApplication at " 
													<< Simulator::Now().GetSeconds() << "s\n";
	}
	});

	Simulator::Run ();

	// ---------------- Printing FlowMonitor results ----------------
	monitor->CheckForLostPackets ();
	Ptr<Ipv4FlowClassifier> classifier = DynamicCast<Ipv4FlowClassifier> (flowmon.GetClassifier ());
	std::map<FlowId, FlowMonitor::FlowStats> stats = monitor->GetFlowStats ();

	std::cout << "\n=== Flow Monitor Results ===\n";

	// Opening CSV file for writing metric results
	std::ofstream csv("random-loss.csv");
	csv << "FlowID,Source,Destination,Throughput(Mbps),AvgDelay(ms),PacketLoss(%)\n";

	for (auto const &flow : stats)
	{
		Ipv4FlowClassifier::FiveTuple t = classifier->FindFlow (flow.first);
		std::string srcName = (ipToName.count(t.sourceAddress) ? ipToName.at(t.sourceAddress) : "Unknown");
		std::string dstName = (ipToName.count(t.destinationAddress) ? ipToName.at(t.destinationAddress) : "Unknown");
		std::cout << "Flow ID: " << flow.first << " | "
						<< srcName << " (" << t.sourceAddress << ":" << t.sourcePort << ") -> "
						<< dstName << " (" << t.destinationAddress << ":" << t.destinationPort << ")\n";
		std::cout << "  Tx Packets: " << flow.second.txPackets << "\n";
		std::cout << "  Rx Packets: " << flow.second.rxPackets << "\n";
		std::cout << "  Tx Bytes:   " << flow.second.txBytes << "\n";
		std::cout << "  Rx Bytes:   " << flow.second.rxBytes << "\n";
		double duration = (flow.second.timeLastRxPacket.GetSeconds () - flow.second.timeFirstTxPacket.GetSeconds ());
		if (duration <= 0.0) duration = simTime;
		double throughput = flow.second.rxBytes * 8.0 / duration / 1024.0 / 1024.0; 
		double avgDelayMs = (flow.second.rxPackets > 0) ? (flow.second.delaySum.GetSeconds () / flow.second.rxPackets * 1000.0) : 0.0;
		double pktLossPct = (flow.second.txPackets > 0) ? ((flow.second.txPackets - flow.second.rxPackets) * 100.0 / flow.second.txPackets) : 0.0;

		std::cout << "  Throughput: " << throughput << " Mbps\n";
		std::cout << "  Packet Loss: " << (flow.second.txPackets - flow.second.rxPackets) << " packets\n";
		if (flow.second.rxPackets > 0)
						std::cout << "  Avg Delay: " << (flow.second.delaySum.GetSeconds () / flow.second.rxPackets) << " s\n";
		std::cout << std::endl;

		csv << flow.first << ","
						<< srcName << ","
						<< dstName << ","
						<< std::fixed << std::setprecision(3) << throughput << ","
						<< std::fixed << std::setprecision(3) << avgDelayMs << ","
						<< std::fixed << std::setprecision(3) << pktLossPct
						<< "\n";
	}

	csv.close();
	std::cout << "CSV metrics written to random-loss.csv\n";

	Simulator::Destroy ();
	std::cout << "NetAnim XML saved to: random-loss-model.xml\n";
	std::cout << "Simulation completed successfully!\n";

	return 0;
}