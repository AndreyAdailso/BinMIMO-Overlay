#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/applications-module.h"
#include "ns3/flow-monitor-module.h"
#include "ns3/nr-module.h"
#include "ns3/mobility-module.h"
#include "ns3/matrix-based-channel-model.h"
#include "ns3/three-gpp-channel-model.h"
#include "ns3/three-gpp-spectrum-propagation-loss-model.h"

#include <array>
#include <cstdint>
#include <fstream>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("binmimo");

namespace
{
class BinMimoBinaryLogger
{
  public:
    explicit BinMimoBinaryLogger(const std::string& prefix)
        : m_srsStream(prefix + "-srs.bin", std::ios::binary | std::ios::trunc),
          m_channelStream(prefix + "-channel.bin", std::ios::binary | std::ios::trunc),
          m_mimoStream(prefix + "-mimo.bin", std::ios::binary | std::ios::trunc)
    {
        NS_ABORT_MSG_IF(!m_srsStream.is_open(), "Falha ao abrir arquivo binário SRS");
        NS_ABORT_MSG_IF(!m_channelStream.is_open(), "Falha ao abrir arquivo binário de canal");
        NS_ABORT_MSG_IF(!m_mimoStream.is_open(), "Falha ao abrir arquivo binário MIMO");

        WriteFileHeader(m_srsStream, "BMIMOSRS");
        WriteFileHeader(m_channelStream, "BMIMOCHN");
        WriteFileHeader(m_mimoStream, "BMIMOMIM");
    }

    void LogSrsMetric(uint16_t cellId, uint16_t rnti, double metricDb, uint8_t metricType)
    {
        WritePod(m_srsStream, static_cast<uint64_t>(Simulator::Now().GetNanoSeconds()));
        WritePod(m_srsStream, cellId);
        WritePod(m_srsStream, rnti);
        WritePod(m_srsStream, metricType); // 0: SINR, 1: SNR
        WritePod(m_srsStream, metricDb);
    }

    void LogMimoFeedback(uint16_t rnti, uint8_t cqi, uint8_t mcs, uint8_t ri)
    {
        WritePod(m_mimoStream, static_cast<uint64_t>(Simulator::Now().GetNanoSeconds()));
        WritePod(m_mimoStream, static_cast<uint8_t>(1)); // tipo 1: CQI feedback
        WritePod(m_mimoStream, rnti);
        WritePod(m_mimoStream, cqi);
        WritePod(m_mimoStream, mcs);
        WritePod(m_mimoStream, ri);
    }

    void LogDlDci(const SfnSf& sfn,
                  uint16_t nodeId,
                  uint16_t cellId,
                  uint16_t rnti,
                  uint8_t bwpId,
                  uint8_t harqId,
                  uint32_t k1Delay,
                  const DciInfoElementTdma& dci)
    {
        WritePod(m_mimoStream, static_cast<uint64_t>(Simulator::Now().GetNanoSeconds()));
        WritePod(m_mimoStream, static_cast<uint8_t>(2)); // tipo 2: DL DCI
        WritePod(m_mimoStream, static_cast<uint32_t>(sfn.GetFrame()));
        WritePod(m_mimoStream, static_cast<uint8_t>(sfn.GetSubframe()));
        WritePod(m_mimoStream, static_cast<uint8_t>(sfn.GetSlot()));
        WritePod(m_mimoStream, nodeId);
        WritePod(m_mimoStream, cellId);
        WritePod(m_mimoStream, rnti);
        WritePod(m_mimoStream, bwpId);
        WritePod(m_mimoStream, harqId);
        WritePod(m_mimoStream, k1Delay);
        WritePod(m_mimoStream, dci.m_rank);
        WritePod(m_mimoStream, dci.m_mcs);
        WritePod(m_mimoStream, dci.m_tbSize);
        WritePod(m_mimoStream, dci.m_ndi);
        WritePod(m_mimoStream, dci.m_rv);
    }

    void LogChannelMatrix(uint16_t cellId,
                          uint16_t rnti,
                          const Ptr<const MatrixBasedChannelModel::ChannelMatrix>& channel)
    {
        if (channel == nullptr)
        {
            return;
        }

        const auto& h = channel->m_channel;
        const uint32_t uSize = static_cast<uint32_t>(h.GetNumRows());
        const uint32_t sSize = static_cast<uint32_t>(h.GetNumCols());
        const uint32_t nSize = static_cast<uint32_t>(h.GetNumPages());

        WritePod(m_channelStream, static_cast<uint64_t>(Simulator::Now().GetNanoSeconds()));
        WritePod(m_channelStream, static_cast<uint64_t>(channel->m_generatedTime.GetNanoSeconds()));
        WritePod(m_channelStream, cellId);
        WritePod(m_channelStream, rnti);
        WritePod(m_channelStream, static_cast<uint32_t>(channel->m_nodeIds.first));
        WritePod(m_channelStream, static_cast<uint32_t>(channel->m_nodeIds.second));
        WritePod(m_channelStream, uSize);
        WritePod(m_channelStream, sSize);
        WritePod(m_channelStream, nSize);

        for (uint32_t u = 0; u < uSize; ++u)
        {
            for (uint32_t s = 0; s < sSize; ++s)
            {
                for (uint32_t n = 0; n < nSize; ++n)
                {
                    const auto coeff = h(u, s, n);
                    const double re = coeff.real();
                    const double im = coeff.imag();
                    WritePod(m_channelStream, re);
                    WritePod(m_channelStream, im);
                }
            }
        }
    }

  private:
    template <typename T>
    static void WritePod(std::ofstream& stream, const T& value)
    {
        stream.write(reinterpret_cast<const char*>(&value), sizeof(T));
    }

    static void WriteFileHeader(std::ofstream& stream, const char (&magic)[9])
    {
        const uint16_t version = 1;
        const uint16_t headerSize = 20;
        const uint64_t simStartNs = 0;
        stream.write(magic, 8);
        WritePod(stream, version);
        WritePod(stream, headerSize);
        WritePod(stream, simStartNs);
    }

    std::ofstream m_srsStream;
    std::ofstream m_channelStream;
    std::ofstream m_mimoStream;
};

struct UeTelemetryCtx
{
    uint16_t cellId{0};
    Ptr<NrSpectrumPhy> spectrumPhy;
};

std::unique_ptr<BinMimoBinaryLogger> g_logger;
std::unordered_map<uint16_t, UeTelemetryCtx> g_ueByRnti;
std::vector<Ptr<NrUePhy>> g_allUePhys;
Ptr<NrSpectrumPhy> g_gnbSpectrumPhy;

bool
ResolveUeContextByRnti(uint16_t rnti)
{
    if (rnti == 0)
    {
        return false;
    }

    if (g_ueByRnti.find(rnti) != g_ueByRnti.end())
    {
        return true;
    }

    for (const auto& uePhy : g_allUePhys)
    {
        if (uePhy == nullptr)
        {
            continue;
        }
        if (uePhy->GetRnti() == rnti)
        {
            g_ueByRnti[rnti] = UeTelemetryCtx{uePhy->GetCellId(), uePhy->GetSpectrumPhy()};
            NS_LOG_INFO("ResolveUeContextByRnti: mapeado rnti=" << rnti);
            return true;
        }
    }

    return false;
}

Ptr<const MatrixBasedChannelModel::ChannelMatrix>
GetChannelMatrix(const Ptr<NrSpectrumPhy>& gnbSpectrumPhy, const Ptr<NrSpectrumPhy>& ueSpectrumPhy)
{
    if (gnbSpectrumPhy == nullptr || ueSpectrumPhy == nullptr)
    {
        return nullptr;
    }

    auto findThreeGppSplm = [](const Ptr<SpectrumChannel>& channel)
        -> Ptr<ThreeGppSpectrumPropagationLossModel> {
        if (channel == nullptr)
        {
            return nullptr;
        }

        Ptr<PhasedArraySpectrumPropagationLossModel> model =
            channel->GetPhasedArraySpectrumPropagationLossModel();
        while (model != nullptr)
        {
            Ptr<ThreeGppSpectrumPropagationLossModel> threeGpp =
                DynamicCast<ThreeGppSpectrumPropagationLossModel>(model);
            if (threeGpp != nullptr)
            {
                return threeGpp;
            }
            model = model->GetNext();
        }
        return nullptr;
    };

    Ptr<SpectrumChannel> gnbSpectrumChannel = gnbSpectrumPhy->GetSpectrumChannel();
    Ptr<SpectrumChannel> ueSpectrumChannel = ueSpectrumPhy->GetSpectrumChannel();

    Ptr<ThreeGppSpectrumPropagationLossModel> threeGppSplm =
        findThreeGppSplm(gnbSpectrumChannel);
    if (threeGppSplm == nullptr)
    {
        threeGppSplm = findThreeGppSplm(ueSpectrumChannel);
    }
    if (threeGppSplm == nullptr)
    {
        NS_LOG_WARN("GetChannelMatrix: ThreeGppSpectrumPropagationLossModel não encontrado na cadeia");
        return nullptr;
    }

    Ptr<MatrixBasedChannelModel> matrixModel = threeGppSplm->GetChannelModel();
    Ptr<ThreeGppChannelModel> threeGppChannelModel = DynamicCast<ThreeGppChannelModel>(matrixModel);
    if (threeGppChannelModel == nullptr)
    {
        NS_LOG_WARN("GetChannelMatrix: ChannelModel não é ThreeGppChannelModel");
        return nullptr;
    }

    Ptr<PhasedArrayModel> gnbAntenna = gnbSpectrumPhy->GetAntenna()->GetObject<PhasedArrayModel>();
    Ptr<PhasedArrayModel> ueAntenna = ueSpectrumPhy->GetAntenna()->GetObject<PhasedArrayModel>();
    if (gnbAntenna == nullptr || ueAntenna == nullptr)
    {
        NS_LOG_WARN("GetChannelMatrix: antena phased-array não disponível");
        return nullptr;
    }

    Ptr<const MatrixBasedChannelModel::ChannelMatrix> channel =
        threeGppChannelModel->GetChannel(gnbSpectrumPhy->GetMobility(),
                                         ueSpectrumPhy->GetMobility(),
                                         gnbAntenna,
                                         ueAntenna);
    if (channel == nullptr)
    {
        NS_LOG_WARN("GetChannelMatrix: GetChannel retornou nullptr");
    }
    return channel;
}

void MaybeLogChannel(uint16_t cellId, uint16_t rnti)
{
    NS_LOG_INFO("MaybeLogChannel entry: cellId=" << cellId << ", rnti=" << rnti << ", gnb=" << (void*)PeekPointer(g_gnbSpectrumPhy));
    if (!g_logger || g_gnbSpectrumPhy == nullptr)
    {
        NS_LOG_WARN("MaybeLogChannel early return: logger or gnb null");
        return;
    }

    ResolveUeContextByRnti(rnti);
    auto it = g_ueByRnti.find(rnti);
    if (it == g_ueByRnti.end())
    {
        NS_LOG_WARN("MaybeLogChannel early return: rnti " << rnti << " not found");
        return;
    }

    const auto& ueCtx = it->second;
    if (ueCtx.spectrumPhy == nullptr)
    {
        NS_LOG_WARN("MaybeLogChannel early return: ue spectrumPhy null");
        return;
    }

    Ptr<const MatrixBasedChannelModel::ChannelMatrix> channel =
        GetChannelMatrix(g_gnbSpectrumPhy, ueCtx.spectrumPhy);
    NS_LOG_INFO("MaybeLogChannel retrieved channel ptr=" << (void*)PeekPointer(channel));
    g_logger->LogChannelMatrix(cellId, rnti, channel);
}

void OnSrsSinrReport(uint16_t cellId, uint16_t rnti, double sinrDb)
{
    if (!g_logger)
    {
        return;
    }
    g_logger->LogSrsMetric(cellId, rnti, sinrDb, 0);
    NS_LOG_INFO("SRS SINR report: cellId=" << cellId << ", rnti=" << rnti << ", calling MaybeLogChannel");
    MaybeLogChannel(cellId, rnti);
}

void OnSrsSnrReport(uint16_t cellId, uint16_t rnti, double snrDb)
{
    if (!g_logger)
    {
        return;
    }
    g_logger->LogSrsMetric(cellId, rnti, snrDb, 1);
}

void OnCqiFeedback(uint16_t rnti, uint8_t cqi, uint8_t mcs, uint8_t ri)
{
    if (!g_logger)
    {
        return;
    }
    g_logger->LogMimoFeedback(rnti, cqi, mcs, ri);
}

void OnUeRxedCtrlMsg(const SfnSf sfnSf,
                     const uint16_t nodeId,
                     const uint16_t rnti,
                     const uint8_t bwpId,
                     Ptr<const NrControlMessage> msg)
{
    if (!g_logger || msg == nullptr)
    {
        return;
    }

    if (msg->GetMessageType() != NrControlMessage::DL_DCI)
    {
        return;
    }

    Ptr<NrControlMessage> mutableMsg = ConstCast<NrControlMessage>(msg);
    Ptr<NrDlDciMessage> dlDciMsg = DynamicCast<NrDlDciMessage>(mutableMsg);
    if (dlDciMsg == nullptr)
    {
        return;
    }

    auto dci = dlDciMsg->GetDciInfoElement();
    if (!dci)
    {
        return;
    }

    auto ueIt = g_ueByRnti.find(rnti);
    uint16_t cellId = (ueIt != g_ueByRnti.end()) ? ueIt->second.cellId : 0;

    g_logger->LogDlDci(sfnSf, nodeId, cellId, rnti, bwpId, dci->m_harqProcess, dlDciMsg->GetK1Delay(), *dci);
}
} // namespace

int main (){
    NodeContainer gnbContainer;
    gnbContainer.Create(1);
    NodeContainer ueContainer;
    ueContainer.Create(1);

    MobilityHelper gnbMobility;
    // Alocador de posição explícito para a gNB
    Ptr<ListPositionAllocator> gnbPositionAlloc = CreateObject<ListPositionAllocator>();
    gnbPositionAlloc->Add(Vector(0.0, 0.0, 25.0));
    gnbMobility.SetPositionAllocator(gnbPositionAlloc);
    gnbMobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    gnbMobility.Install(gnbContainer);

    MobilityHelper ueMobility;
    Ptr<ListPositionAllocator> uePositionAlloc = CreateObject<ListPositionAllocator>();
    uePositionAlloc->Add(Vector(10.0, 0.0, 1.5));
    ueMobility.SetPositionAllocator(uePositionAlloc);
    ueMobility.SetMobilityModel("ns3::ConstantVelocityMobilityModel");
    ueMobility.Install(ueContainer);

    Ptr<ConstantVelocityMobilityModel> ueVelocity0 =
        ueContainer.Get(0)->GetObject<ConstantVelocityMobilityModel>();
    ueVelocity0->SetVelocity(Vector(25.0, 0.0, 0.0));

    Simulator::Schedule(Seconds(30.0),
                        &ConstantVelocityMobilityModel::SetVelocity,
                        ueVelocity0,
                        Vector(-22.0, 6.0, 0.0));
    Simulator::Schedule(Seconds(60.0),
                        &ConstantVelocityMobilityModel::SetVelocity,
                        ueVelocity0,
                        Vector(15.0, -12.0, 0.0));
    Simulator::Schedule(Seconds(90.0),
                        &ConstantVelocityMobilityModel::SetVelocity,
                        ueVelocity0,
                        Vector(-10.0, 15.0, 0.0));

    // Helpers NR: EPC deve ser ligado ao NrHelper ANTES da instalação dos devices
    Ptr<RealisticBeamformingHelper> realisticBfHelper = CreateObject<RealisticBeamformingHelper>();
    realisticBfHelper->SetBeamformingMethod(RealisticBeamformingAlgorithm::GetTypeId());
    Ptr<NrPointToPointEpcHelper> nrEpcHelper = CreateObject<NrPointToPointEpcHelper>();
    Ptr<NrHelper> nrHelper = CreateObject<NrHelper>();
    nrHelper->SetBeamformingHelper(realisticBfHelper);
    nrHelper->SetGnbBeamManagerTypeId(RealisticBfManager::GetTypeId());
    nrHelper->SetGnbBeamManagerAttribute("TriggerEvent", EnumValue(RealisticBfManager::SRS_COUNT));
    nrHelper->SetEpcHelper(nrEpcHelper);

    double centralFrequency = 3.5e9;
    double bandwidth = 20e6;
    CcBwpCreator::SimpleOperationBandConf bandConf(centralFrequency, bandwidth, 1);
    std::vector<CcBwpCreator::SimpleOperationBandConf> bandConfs{bandConf};

    auto bwpsResult = nrHelper->CreateBandwidthParts(bandConfs, "UMa", "Default", "ThreeGpp");
    BandwidthPartInfoPtrVector allBwps = bwpsResult.second;

    NrHelper::AntennaParams apGnb;
    apGnb.nAntCols = 2;
    apGnb.nAntRows = 2;

    NrHelper::AntennaParams apUe;
    apUe.nAntCols = 1;
    apUe.nAntRows = 1;
    nrHelper->SetupGnbAntennas(apGnb);
    nrHelper->SetupUeAntennas(apUe);

    nrHelper->SetGnbPhyAttribute("Numerology", UintegerValue(0));
    nrHelper->SetGnbPhyAttribute("TxPower", DoubleValue(30.0)); // dBm
    nrHelper->SetUePhyAttribute("TxPower", DoubleValue(23.0));   // dBm

    // Instala dispositivos NR em gNB e UE
    NetDeviceContainer gnbDevs = nrHelper->InstallGnbDevice(gnbContainer, allBwps);
    NetDeviceContainer ueDevs = nrHelper->InstallUeDevice(ueContainer, allBwps);

    // Instala pilha IP nas UEs
    InternetStackHelper internet;
    internet.Install(ueContainer);

    // Anexa UE à gNB mais próxima (com EPC já configurado)
    nrHelper->AttachToClosestGnb(ueDevs, gnbDevs);

    g_logger = std::make_unique<BinMimoBinaryLogger>("binmimo");

    Ptr<NrGnbPhy> gnbPhy = NrHelper::GetGnbPhy(gnbDevs.Get(0), 0);
    g_gnbSpectrumPhy = gnbPhy ? gnbPhy->GetSpectrumPhy() : nullptr;
    if (gnbPhy)
    {
        Simulator::Schedule(Seconds(20.0), &NrGnbPhy::SetTxPower, gnbPhy, 26.0);
        Simulator::Schedule(Seconds(40.0), &NrGnbPhy::SetTxPower, gnbPhy, 32.0);
        Simulator::Schedule(Seconds(60.0), &NrGnbPhy::SetTxPower, gnbPhy, 24.0);
        Simulator::Schedule(Seconds(80.0), &NrGnbPhy::SetTxPower, gnbPhy, 30.0);
        Simulator::Schedule(Seconds(100.0), &NrGnbPhy::SetTxPower, gnbPhy, 27.0);
    }
    if (g_gnbSpectrumPhy)
    {
        g_gnbSpectrumPhy->AddSrsSinrReportCallback(MakeCallback(&OnSrsSinrReport));
        g_gnbSpectrumPhy->AddSrsSnrReportCallback(MakeCallback(&OnSrsSnrReport));
    }

    for (auto it = ueDevs.Begin(); it != ueDevs.End(); ++it)
    {
        Ptr<NrUePhy> uePhy = NrHelper::GetUePhy(*it, 0);
        if (!uePhy)
        {
            continue;
        }

        g_allUePhys.push_back(uePhy);
        const uint16_t rnti = uePhy->GetRnti();
        if (rnti != 0)
        {
            g_ueByRnti[rnti] = UeTelemetryCtx{uePhy->GetCellId(), uePhy->GetSpectrumPhy()};
        }

        uePhy->TraceConnectWithoutContext("CqiFeedbackTrace", MakeCallback(&OnCqiFeedback));
        uePhy->TraceConnectWithoutContext("UePhyRxedCtrlMsgsTrace", MakeCallback(&OnUeRxedCtrlMsg));
    }

    // Finaliza configuração das células
    for (auto it = gnbDevs.Begin(); it != gnbDevs.End(); ++it)
    {
        Ptr<NrGnbNetDevice> gnb = DynamicCast<NrGnbNetDevice>(*it);
        if (gnb)
        {
            gnb->UpdateConfig();
        }
    }

    for (auto it = ueDevs.Begin(); it != ueDevs.End(); ++it)
    {
        Ptr<NrUeNetDevice> ue = DynamicCast<NrUeNetDevice>(*it);
        if (ue)
        {
            ue->UpdateConfig();
        }
    }

    // Endereços IP para as UEs via EPC
    Ipv4InterfaceContainer ueIpIfaces = nrEpcHelper->AssignUeIpv4Address(ueDevs);
    Ipv4Address ueAddr = ueIpIfaces.GetAddress(0);

    // Ativar bearer dedicado simples para tráfego UDP downlink
    NrEpsBearer epsBearer(NrEpsBearer::NGBR_LOW_LAT_EMBB);
    Ptr<NrEpcTft> dlTft = Create<NrEpcTft>();
    NrEpcTft::PacketFilter dlPf;
    dlPf.localPortStart = 1234;
    dlPf.localPortEnd = 1234;
    dlTft->Add(dlPf);
    nrHelper->ActivateDedicatedEpsBearer(ueDevs.Get(0), epsBearer, dlTft);

    // Servidor UDP na UE
    UdpServerHelper udpServer(1234);
    ApplicationContainer serverApps = udpServer.Install(ueContainer.Get(0));
    serverApps.Start(Seconds(0.1));
    serverApps.Stop(Seconds(120.0));

    // Cliente UDP no nó PGW (lado "rede"), enviando tráfego para a UE
    Ptr<Node> pgw = nrEpcHelper->GetPgwNode();
    UdpClientHelper udpClient(ueAddr, 1234);
    udpClient.SetAttribute("Interval", TimeValue(MilliSeconds(1))); // 1000 pps
    udpClient.SetAttribute("PacketSize", UintegerValue(1200));
    udpClient.SetAttribute("MaxPackets", UintegerValue(120000)); // 120 s * 1000 pps
    ApplicationContainer clientApps = udpClient.Install(pgw);
    clientApps.Start(Seconds(0.2));
    clientApps.Stop(Seconds(120.0));

    // Monitor de fluxo para throughput/delay médios
    FlowMonitorHelper flowmonHelper;
    NodeContainer endpoints;
    endpoints.Add(pgw);
    endpoints.Add(ueContainer.Get(0));
    Ptr<FlowMonitor> monitor = flowmonHelper.Install(endpoints);

    // Tempo de simulação suficiente para a UE se afastar e receber pacotes
    Simulator::Stop(Seconds(120.0));
    Simulator::Run();

    // Estatísticas básicas de throughput e delay
    monitor->CheckForLostPackets();
    Ptr<Ipv4FlowClassifier> classifier =
        DynamicCast<Ipv4FlowClassifier>(flowmonHelper.GetClassifier());
    auto stats = monitor->GetFlowStats();

    double simTime = 120.0 - 0.2; // app ativa de 0.2s a 120.0s
    for (const auto& it : stats)
    {
        Ipv4FlowClassifier::FiveTuple t = classifier->FindFlow(it.first);
        double throughputMbps = it.second.rxBytes * 8.0 / (simTime * 1e6);
        double meanDelayMs = 0.0;
        if (it.second.rxPackets > 0)
        {
            meanDelayMs = 1000.0 * it.second.delaySum.GetSeconds() / it.second.rxPackets;
        }

        std::cout << "Flow " << it.first << " (" << t.sourceAddress << ":" << t.sourcePort
                  << " -> " << t.destinationAddress << ":" << t.destinationPort << ")" << std::endl;
        std::cout << "  RxBytes=" << it.second.rxBytes << std::endl;
        std::cout << "  Throughput=" << throughputMbps << " Mbps" << std::endl;
        std::cout << "  MeanDelay=" << meanDelayMs << " ms" << std::endl;
    }

    Simulator::Destroy();

    g_ueByRnti.clear();
    g_allUePhys.clear();
    g_gnbSpectrumPhy = nullptr;
    g_logger.reset();

    return 0;
}