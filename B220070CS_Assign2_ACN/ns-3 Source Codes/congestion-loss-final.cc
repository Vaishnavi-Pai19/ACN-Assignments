/* Topology:
 * STA1 -- WiFi -- AP1 --  Router1 -- Router2 -- AP2 -- WiFi -- STA2
 *                            |          |
 *                           PC1        PC2
 *
 * TCP variants:
 *  - Wired flows (PC1 <-> PC2 path) : TcpHighSpeed 
 *  - Wireless flows (STA1 <-> STA2) : TcpWestwoodPlus (per-node override on STA1 & STA2)
 *
 * Produces FlowMonitor output and NetAnim XML: congestion-loss-model.xml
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
#include "ns3/traffic-control-module.h"
#include <string>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE ("TwoRoutersWithPcsTcpVariants");

// File that records the TCP congestion window changes
static std::ofstream cwndFile("cwnd-congestion-loss.txt");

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
					ipToName[addr] = name;
			}
		}
	}

	return ipToName;
}

// Callback function to record whenever TCP congestion window changes
static void CwndChange (uint32_t oldCwnd, uint32_t newCwnd)
{
  double time = Simulator::Now().GetSeconds();
  cwndFile << time << "\t" << newCwnd << std::endl;
}


int main (int argc, char *argv[])
{
  double simTime = 120.0;       // Simulation time set as 120 seconds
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
  
  // ---------------- P2P backbone with small queue for congestion ----------------
		PointToPointHelper p2p;
		p2p.SetDeviceAttribute ("DataRate", StringValue ("10Mbps"));   // Bandwidth set to 10 Mbps
		p2p.SetChannelAttribute ("Delay", StringValue ("5ms"));        // Delay set to 5 ms

		// Setting the queue size or R1-R2 link
		p2p.SetQueue("ns3::DropTailQueue", "MaxSize", StringValue("3p"));

		// AP1 <-> Router1 (regular queue)
		NodeContainer ap1_r1 (ap1, router1);
		NetDeviceContainer d_ap1_r1 = p2p.Install (ap1_r1);

		// Router1 <-> Router2 (this will have small queues - 3 packets)
		NodeContainer r1_r2 (router1, router2);
		NetDeviceContainer d_r1_r2 = p2p.Install (r1_r2);

		// For other links, use normal queue size
		p2p.SetQueue("ns3::DropTailQueue", "MaxSize", StringValue("100p"));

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
  phyLeft.SetChannel (channelLeft.Create ());

  WifiHelper wifiLeft;
  wifiLeft.SetStandard (WIFI_STANDARD_80211g);

  wifiLeft.SetRemoteStationManager("ns3::ConstantRateWifiManager",
                                 "DataMode", StringValue("ErpOfdmRate6Mbps"),
                                 "ControlMode", StringValue("ErpOfdmRate6Mbps"));    // Setting ≈ 5 Mbps payload rate for wireless links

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
  phyRight.SetChannel (channelRight.Create ());

  WifiHelper wifiRight;
  wifiRight.SetStandard (WIFI_STANDARD_80211g);

wifiRight.SetRemoteStationManager("ns3::ConstantRateWifiManager",
                                 "DataMode", StringValue("ErpOfdmRate6Mbps"),
                                 "ControlMode", StringValue("ErpOfdmRate6Mbps"));   // Setting ≈ 5 Mbps payload rate for wireless links

  WifiMacHelper macRight;
  Ssid ssidRight ("right-ssid");

  macRight.SetType ("ns3::StaWifiMac",
                    "Ssid", SsidValue (ssidRight),
                    "ActiveProbing", BooleanValue (false));
  NetDeviceContainer dev_sta2 = wifiRight.Install (phyRight, macRight, NodeContainer (sta2));

  macRight.SetType ("ns3::ApWifiMac",
                    "Ssid", SsidValue (ssidRight));
  NetDeviceContainer dev_ap2 = wifiRight.Install (phyRight, macRight, NodeContainer (ap2));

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

  // ---------------- High-Rate TCP Congestion Flows ----------------
		std::cout << "Creating high-rate TCP congestion flows between Router1 and Router2\n";
		std::cout << "Link capacity: 10Mbps, Congestion flows attempting: 100Mbps\n";
		std::cout << "Queue size: 3 packets on R1-R2 link\n";

		// Congestion flow from Router1 -> Router2
		uint16_t congestionPort1 = 9999;
		Address congestionDest1 (InetSocketAddress (if_r1_r2.GetAddress(1), congestionPort1));

		// Sink on Router2 for Router1->Router2 flow
		PacketSinkHelper congestionSink1 ("ns3::TcpSocketFactory", 
																																					InetSocketAddress (Ipv4Address::GetAny(), congestionPort1));
		ApplicationContainer sinkApp1 = congestionSink1.Install (router2);
		sinkApp1.Start (Seconds (0.0));
		sinkApp1.Stop (Seconds (simTime));

		// Source on Router1 for Router1->Router2 flow  
		BulkSendHelper congestionApp1("ns3::TcpSocketFactory", congestionDest1);
		congestionApp1.SetAttribute("SendSize", UintegerValue(1024));
		congestionApp1.SetAttribute("MaxBytes", UintegerValue(0)); 
		ApplicationContainer srcApp1 = congestionApp1.Install(router1);
		srcApp1.Start(Seconds(5.0));
		srcApp1.Stop(Seconds(25.0));

		// Congestion flow from Router2 -> Router1 
		uint16_t congestionPort2 = 9998;
		Address congestionDest2 (InetSocketAddress (if_r1_r2.GetAddress(0), congestionPort2));

		// Sink on Router1 for Router2->Router1 flow
		PacketSinkHelper congestionSink2 ("ns3::TcpSocketFactory", 
																																					InetSocketAddress (Ipv4Address::GetAny(), congestionPort2));
		ApplicationContainer sinkApp2 = congestionSink2.Install (router1);
		sinkApp2.Start (Seconds (0.0));
		sinkApp2.Stop (Seconds (simTime));

		// Source on Router2 for Router2->Router1 flow
		BulkSendHelper congestionApp2("ns3::TcpSocketFactory", congestionDest2);
		congestionApp2.SetAttribute("SendSize", UintegerValue(1024));
		congestionApp2.SetAttribute("MaxBytes", UintegerValue(0)); 
		ApplicationContainer srcApp2 = congestionApp2.Install(router2);
		srcApp2.Start(Seconds(5.5)); 
		srcApp2.Stop(Seconds(25.0));

  // ---------------- Main Output Flows ----------------
  // Flow A: STA1 -> STA2 (wireless path)  (WestwoodPlus if available)
  uint16_t portA = 8080;
  Address sinkAddrA (InetSocketAddress (if_sta2.GetAddress (0), portA));
  PacketSinkHelper sinkHelperA ("ns3::TcpSocketFactory", InetSocketAddress (Ipv4Address::GetAny (), portA));
  ApplicationContainer sinkAppA = sinkHelperA.Install (sta2);
  sinkAppA.Start (Seconds (0.1));
  sinkAppA.Stop (Seconds (simTime));

  BulkSendHelper srcA ("ns3::TcpSocketFactory", sinkAddrA);
  srcA.SetAttribute ("SendSize", UintegerValue (1024));
  srcA.SetAttribute ("MaxBytes", UintegerValue (0)); 
  ApplicationContainer srcAppA = srcA.Install (sta1);
  srcAppA.Start (Seconds (1.0));
  srcAppA.Stop (Seconds (simTime));

  // Flow B: PC1 -> PC2 (wired path) 
  uint16_t portB = 9090;
  Ipv4Address pc2Addr = if_r2_pc2.GetAddress (1);
  Address sinkAddrB (InetSocketAddress (pc2Addr, portB));
  PacketSinkHelper sinkHelperB ("ns3::TcpSocketFactory", InetSocketAddress (Ipv4Address::GetAny (), portB));
  ApplicationContainer sinkAppB = sinkHelperB.Install (pc2);
  sinkAppB.Start (Seconds (0.1));
  sinkAppB.Stop (Seconds (simTime));

  BulkSendHelper srcB ("ns3::TcpSocketFactory", sinkAddrB);
  srcB.SetAttribute ("SendSize", UintegerValue (1024));
  srcB.SetAttribute ("MaxBytes", UintegerValue (0)); 
  ApplicationContainer srcAppB = srcB.Install (pc1);
  srcAppB.Start (Seconds (2.0));
  srcAppB.Stop (Seconds (simTime));

  // ---------------- Additional WiFi Flows ----------------
  // Flow C: STA1 -> AP1 (uplink)
  uint16_t portC = 10010;
  Address sinkAddrC (InetSocketAddress (if_ap1.GetAddress (0), portC));
  PacketSinkHelper sinkHelperC ("ns3::TcpSocketFactory", InetSocketAddress (Ipv4Address::GetAny (), portC));
  ApplicationContainer sinkAppC = sinkHelperC.Install (ap1);
  sinkAppC.Start (Seconds (0.1));
  sinkAppC.Stop (Seconds (simTime));

  BulkSendHelper srcC ("ns3::TcpSocketFactory", sinkAddrC);
  srcC.SetAttribute ("SendSize", UintegerValue (1024));
  srcC.SetAttribute ("MaxBytes", UintegerValue (0)); // unlimited
  ApplicationContainer srcAppC = srcC.Install (sta1);
  srcAppC.Start (Seconds (3.0));
  srcAppC.Stop (Seconds (simTime));

  // Flow D: AP2 -> STA2 (downlink)
  uint16_t portD = 10020;
  Address sinkAddrD (InetSocketAddress (if_sta2.GetAddress (0), portD));
  PacketSinkHelper sinkHelperD ("ns3::TcpSocketFactory", InetSocketAddress (Ipv4Address::GetAny (), portD));
  ApplicationContainer sinkAppD = sinkHelperD.Install (sta2);
  sinkAppD.Start (Seconds (0.1));
  sinkAppD.Stop (Seconds (simTime));

  BulkSendHelper srcD ("ns3::TcpSocketFactory", sinkAddrD);
  srcD.SetAttribute ("SendSize", UintegerValue (1024));
  srcD.SetAttribute ("MaxBytes", UintegerValue (0)); 
  ApplicationContainer srcAppD = srcD.Install (ap2);
  srcAppD.Start (Seconds (3.5)); 
  srcAppD.Stop (Seconds (simTime));

  // ---------------- FlowMonitor ----------------
  FlowMonitorHelper flowmon;
  Ptr<FlowMonitor> monitor = flowmon.InstallAll ();

  // ---------------- NetAnim ----------------
  AnimationInterface anim ("congestion-loss-model.xml");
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

  // --- Node names for clarity in NetAnim ---
  anim.UpdateNodeDescription (sta1, "Wireless STA1");
  anim.UpdateNodeDescription (ap1,  "AP1");
  anim.UpdateNodeDescription (router1, "R1");
  anim.UpdateNodeDescription (router2, "R2");
  anim.UpdateNodeDescription (ap2,  "AP2");
  anim.UpdateNodeDescription (sta2, "Wireless STA2");
  anim.UpdateNodeDescription (pc1,  "Wired PC1");
  anim.UpdateNodeDescription (pc2,  "Wired PC2");

  Simulator::Stop (Seconds (simTime));
  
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
  std::ofstream csvFile("congestion-loss.csv");
  csvFile << "FlowID,Source,Destination,Throughput(Mbps),AvgDelay(ms),PacketLoss(%)\n";

  for (auto const &flow : stats)
	{
			Ipv4FlowClassifier::FiveTuple t = classifier->FindFlow (flow.first);

			std::string srcName = (ipToName.count(t.sourceAddress) ? ipToName.at(t.sourceAddress) : "Unknown");
			std::string dstName = (ipToName.count(t.destinationAddress) ? ipToName.at(t.destinationAddress) : "Unknown");

			uint32_t txPackets = flow.second.txPackets;
			uint32_t rxPackets = flow.second.rxPackets;
			uint32_t lostPackets = txPackets - rxPackets;

			double duration = (flow.second.timeLastRxPacket.GetSeconds () - flow.second.timeFirstTxPacket.GetSeconds ());
			if (duration <= 0.0) duration = simTime;

			double throughput = flow.second.rxBytes * 8.0 / duration / 1024.0 / 1024.0; // Mbps
			double avgDelay = (rxPackets > 0) ? (flow.second.delaySum.GetSeconds () / rxPackets * 1000.0) : 0.0; // ms
			double lossRatio = (txPackets > 0) ? (double)(lostPackets) / txPackets * 100.0 : 0.0;

			// Printing to console
			std::cout << "Flow ID: " << flow.first << " | "
													<< srcName << " (" << t.sourceAddress << ":" << t.sourcePort << ") -> "
													<< dstName << " (" << t.destinationAddress << ":" << t.destinationPort << ")\n";

			std::cout << "  Tx Packets: " << txPackets << "\n";
			std::cout << "  Rx Packets: " << rxPackets << "\n";
			std::cout << "  Tx Bytes:   " << flow.second.txBytes << "\n";
			std::cout << "  Rx Bytes:   " << flow.second.rxBytes << "\n";
			std::cout << "  Throughput: " << throughput << " Mbps\n";
			std::cout << "  Avg Delay: " << avgDelay << " ms\n";
			std::cout << "  Packet Loss: " << lostPackets << " packets (" << lossRatio << "%)\n";
			std::cout << std::endl;

			// Writing to CSV
			csvFile << flow.first << ","
											<< srcName << ","
											<< dstName << ","
											<< throughput << ","
											<< avgDelay << ","
											<< lossRatio << "\n";
	}

  csvFile.close ();
  std::cout << "Metrics written to congestion-loss.csv\n";

  Simulator::Destroy ();
  std::cout << "NetAnim XML saved to: congestion-loss-model.xml\n";
  std::cout << "Simulation completed successfully!\n";

  return 0;
}