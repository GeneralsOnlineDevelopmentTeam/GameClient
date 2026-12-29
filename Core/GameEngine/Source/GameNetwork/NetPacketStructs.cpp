/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 TheSuperHackers
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include "PreRTS.h"
#include "GameNetwork/NetPacketStructs.h"

#include "GameNetwork/GameMessageParser.h"
#include "GameNetwork/NetCommandRef.h"

#include <Utility/algorithm_adapter.h>

////////////////////////////////////////////////////////////////////////////////

size_t SmallNetPacketCommandBase::getSize(const SmallNetPacketCommandBaseSelect *select)
{
	size_t size = 0;

	if (select != nullptr)
	{
		if (select->useCommandType)
		{
			size += sizeof(NetPacketCommandTypeField);
		}
		if (select->useRelay)
		{
			size += sizeof(NetPacketRelayField);
#if defined(GENONLINE)
			size += network::relayHighBytes();
#endif
		}
		if (select->useFrame)
		{
			size += sizeof(NetPacketFrameField);
		}
		if (select->usePlayerId)
		{
			size += sizeof(NetPacketPlayerIdField);
		}
		if (select->useCommandId)
		{
			size += sizeof(NetPacketCommandIdField);
		}
		size += sizeof(NetPacketDataField);
	}
	else
	{
		size += network::commandBaseSize<SmallNetPacketCommandBase::CommandBase>();
	}
	return size;
}

size_t SmallNetPacketCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref, const SmallNetPacketCommandBaseSelect *select)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	base.commandId.commandId = msg->getID();

	size_t size = 0;

	if (select != nullptr)
	{
		// If necessary, put the command type into the packet.
		if (select->useCommandType)
		{
			size += network::writePrimitive(buffer + size, base.commandType);
		}
		// If necessary, put the relay into the packet.
		if (select->useRelay)
		{
			size += network::writePrimitive(buffer + size, base.relay);
#if defined(GENONLINE)
			if (network::relayHighBytes() != 0)
				size += network::writePrimitive(buffer + size, static_cast<UnsignedByte>(ref.getRelay() >> 8));
#endif
		}
		// If necessary, put the execution frame into the packet.
		if (select->useFrame)
		{
			size += network::writePrimitive(buffer + size, base.frame);
		}
		// If necessary, put the player ID into the packet.
		if (select->usePlayerId)
		{
			size += network::writePrimitive(buffer + size, base.playerId);
		}
		// If necessary, put the command ID into the packet.
		if (select->useCommandId)
		{
			size += network::writePrimitive(buffer + size, base.commandId);
		}
		// Always write the data header and mark the end of the command.
		size += network::writePrimitive(buffer + size, base.dataHeader);
	}
	else
	{
		size += network::writeCommandBase(buffer + size, base, ref.getRelay());
	}
	return size;
}

size_t SmallNetPacketCommandBase::readMessage(NetCommandRef *&ref, ReadBase &base, NetPacketBuf buf)
{
	size_t size = 0;

	while (size < buf.size())
	{
		switch (buf[size])
		{
		case NetPacketFieldTypes::CommandType:
			size += network::readObject(base.commandType, buf.offset(size));
			break;
		case NetPacketFieldTypes::Relay:
			size += network::readObject(base.relay, buf.offset(size));
#if defined(GENONLINE)
			base.relayHigh = 0;
			if (network::relayHighBytes() != 0)
				size += network::readObject(base.relayHigh, buf.offset(size));
#endif
			break;
		case NetPacketFieldTypes::Frame:
			size += network::readObject(base.frame, buf.offset(size));
			break;
		case NetPacketFieldTypes::PlayerId:
			size += network::readObject(base.playerId, buf.offset(size));
			break;
		case NetPacketFieldTypes::CommandId:
			size += network::readObject(base.commandId, buf.offset(size));
			break;
		case NetPacketFieldTypes::Data:
		{
			size += network::readObject(base.dataHeader, buf.offset(size));
			// The data field marks the end of the command base.
			if (NetCommandMsg* msg = constructNetCommandMsg(base))
			{
				ref = NEW_NETCOMMANDREF(msg);
				ref->setRelay(base.getRelay());
				msg->detach();
			}
			return size;
		}
		case NetPacketFieldTypes::Repeat:
		default:
			DEBUG_CRASH(("SmallNetPacketCommandBase::readBytes: Unexpected field type '%c' encountered.", buf[size]));
			return size + 1;
		}
	}

	return size;
}

NetCommandMsg *SmallNetPacketCommandBase::constructNetCommandMsg(const CommandBase &base)
{
	NetCommandMsg *msg = nullptr;
	NetCommandType commandType = static_cast<NetCommandType>(base.commandType.commandType);

	switch (commandType)
	{
	case NETCOMMANDTYPE_GAMECOMMAND:
		msg = newInstance(NetGameCommandMsg);
		break;
	case NETCOMMANDTYPE_ACKBOTH:
		msg = newInstance(NetAckBothCommandMsg);
		break;
	case NETCOMMANDTYPE_ACKSTAGE1:
		msg = newInstance(NetAckStage1CommandMsg);
		break;
	case NETCOMMANDTYPE_ACKSTAGE2:
		msg = newInstance(NetAckStage2CommandMsg);
		break;
	case NETCOMMANDTYPE_FRAMEINFO:
		msg = newInstance(NetFrameCommandMsg);
		break;
	case NETCOMMANDTYPE_PLAYERLEAVE:
		msg = newInstance(NetPlayerLeaveCommandMsg);
		break;
	case NETCOMMANDTYPE_RUNAHEADMETRICS:
		msg = newInstance(NetRunAheadMetricsCommandMsg);
		break;
	case NETCOMMANDTYPE_RUNAHEAD:
		msg = newInstance(NetRunAheadCommandMsg);
		break;
	case NETCOMMANDTYPE_DESTROYPLAYER:
		msg = newInstance(NetDestroyPlayerCommandMsg);
		break;
	case NETCOMMANDTYPE_KEEPALIVE:
		msg = newInstance(NetKeepAliveCommandMsg);
		break;
	case NETCOMMANDTYPE_DISCONNECTKEEPALIVE:
		msg = newInstance(NetDisconnectKeepAliveCommandMsg);
		break;
	case NETCOMMANDTYPE_DISCONNECTPLAYER:
		msg = newInstance(NetDisconnectPlayerCommandMsg);
		break;
	case NETCOMMANDTYPE_PACKETROUTERQUERY:
		msg = newInstance(NetPacketRouterQueryCommandMsg);
		break;
	case NETCOMMANDTYPE_PACKETROUTERACK:
		msg = newInstance(NetPacketRouterAckCommandMsg);
		break;
	case NETCOMMANDTYPE_DISCONNECTCHAT:
		msg = newInstance(NetDisconnectChatCommandMsg);
		break;
	case NETCOMMANDTYPE_DISCONNECTVOTE:
		msg = newInstance(NetDisconnectVoteCommandMsg);
		break;
	case NETCOMMANDTYPE_CHAT:
		msg = newInstance(NetChatCommandMsg);
		break;
	case NETCOMMANDTYPE_PROGRESS:
		msg = newInstance(NetProgressCommandMsg);
		break;
	case NETCOMMANDTYPE_LOADCOMPLETE:
		msg = newInstance(NetLoadCompleteCommandMsg);
		break;
	case NETCOMMANDTYPE_TIMEOUTSTART:
		msg = newInstance(NetTimeOutGameStartCommandMsg);
		break;
	case NETCOMMANDTYPE_WRAPPER:
		msg = newInstance(NetWrapperCommandMsg);
		break;
	case NETCOMMANDTYPE_FILE:
		msg = newInstance(NetFileCommandMsg);
		break;
	case NETCOMMANDTYPE_FILEANNOUNCE:
		msg = newInstance(NetFileAnnounceCommandMsg);
		break;
	case NETCOMMANDTYPE_FILEPROGRESS:
		msg = newInstance(NetFileProgressCommandMsg);
		break;
	case NETCOMMANDTYPE_DISCONNECTFRAME:
		msg = newInstance(NetDisconnectFrameCommandMsg);
		break;
	case NETCOMMANDTYPE_DISCONNECTSCREENOFF:
		msg = newInstance(NetDisconnectScreenOffCommandMsg);
		break;
	case NETCOMMANDTYPE_FRAMERESENDREQUEST:
		msg = newInstance(NetFrameResendRequestCommandMsg);
		break;
#if defined(GENONLINE)
	case NETCOMMANDTYPE_SIGNEDFRAMEINFO:
		// read back into a plain frame info that keeps the signature, see NetFrameCommandMsg::readMessageData
		msg = newInstance(NetFrameCommandMsg);
		msg->setNetCommandType(NETCOMMANDTYPE_SIGNEDFRAMEINFO);
		break;
	case NETCOMMANDTYPE_SIGNATURES:
		msg = newInstance(NetSignaturesCommandMsg);
		break;
#endif
	default:
		DEBUG_CRASH(("SmallNetPacketCommandBase::constructNetCommandMsg: Unexpected command type '%d' encountered.", commandType));
		return nullptr;
	}

	DEBUG_ASSERTCRASH(commandType == msg->getNetCommandType(),
		("SmallNetPacketCommandBase::constructNetCommandMsg: Read command type '%d' does not match created command '%d'.", commandType, msg->getNetCommandType()));

	msg->setNetCommandType(static_cast<NetCommandType>(base.commandType.commandType));
	msg->setExecutionFrame(base.frame.frame);
	msg->setPlayerID(base.playerId.playerId);
	msg->setID(base.commandId.commandId);

	return msg;
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketAckCommand
////////////////////////////////////////////////////////////////////////////////

size_t NetPacketAckCommandData::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(ref.getCommand());
	FixedData data;
	data.commandId = cmdMsg->getCommandID();
	data.originalPlayerId = cmdMsg->getOriginalPlayerID();

	return network::writeObject(buffer, data);
}

size_t NetPacketAckCommandData::readMessage(NetCommandRef &ref, NetPacketBuf buf)
{
	CommandMsg *cmdMsg = static_cast<CommandMsg *>(ref.getCommand());
	FixedData data;
	data.commandId = 0;
	data.originalPlayerId = 0;

	size_t size = network::readObject(data, buf);
	cmdMsg->setCommandID(data.commandId);
	cmdMsg->setOriginalPlayerID(data.originalPlayerId);

	return size;
}

size_t NetPacketAckCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	//base.relay.relay = ref.getRelay();
	//base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	//base.commandId.commandId = msg->getID();

	return network::writeObject(buffer, base);
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketFrameCommand
////////////////////////////////////////////////////////////////////////////////

size_t NetPacketFrameCommandData::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(ref.getCommand());
	FixedData data;
	data.commandCount = cmdMsg->getCommandCount();

	return network::writeObject(buffer, data);
}

size_t NetPacketFrameCommandData::readMessage(NetCommandRef &ref, NetPacketBuf buf)
{
	CommandMsg *cmdMsg = static_cast<CommandMsg *>(ref.getCommand());
	FixedData data;
	data.commandCount = 0;

	size_t size = network::readObject(data, buf);
	cmdMsg->setCommandCount(data.commandCount);

	return size;
}

size_t NetPacketFrameCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketPlayerLeaveCommand
////////////////////////////////////////////////////////////////////////////////

size_t NetPacketPlayerLeaveCommandData::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(ref.getCommand());
	FixedData data;
	data.leavingPlayerId = cmdMsg->getLeavingPlayerID();

	return network::writeObject(buffer, data);
}

size_t NetPacketPlayerLeaveCommandData::readMessage(NetCommandRef &ref, NetPacketBuf buf)
{
	CommandMsg *cmdMsg = static_cast<CommandMsg *>(ref.getCommand());
	FixedData data;
	data.leavingPlayerId = 0;

	size_t size = network::readObject(data, buf);
	cmdMsg->setLeavingPlayerID(data.leavingPlayerId);

	return size;
}

size_t NetPacketPlayerLeaveCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketRunAheadMetricsCommand
////////////////////////////////////////////////////////////////////////////////

#if defined(GENONLINE)
// GenOnline @feature arcticdolphin 28/11/2026 The per sender fields go on the wire for the slots of the game only, so an 8 slot game sends the bytes of before.
size_t NetPacketRunAheadMetricsCommandData::getSize(const NetCommandMsg &)
{
	const Int slots = GenOnlineNetworkSlotCount();
	return sizeof(Real) + sizeof(UnsignedShort) + slots * (sizeof(Byte) + sizeof(UnsignedByte)) + sizeof(UnsignedShort);
}

size_t NetPacketRunAheadMetricsCommandData::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(ref.getCommand());
	const Int slots = GenOnlineNetworkSlotCount();
	size_t size = 0;
	size += network::writePrimitive(buffer + size, (Real)cmdMsg->getAverageLatency());
	size += network::writePrimitive(buffer + size, (UnsignedShort)cmdMsg->getAverageFps());
	for (Int slot = 0; slot < slots; ++slot) {
		const Int lowest = cmdMsg->getCushionMin(slot);
		size += network::writePrimitive(buffer + size, (lowest == CommandMsg::NO_CUSHION) ? (Byte)-128 : (Byte)clampLowFirst<Int>(lowest, -127, 127));
	}
	for (Int slot = 0; slot < slots; ++slot) {
		size += network::writePrimitive(buffer + size, (UnsignedByte)clampLowFirst<Int>(cmdMsg->getLate(slot), 0, 255));
	}
	const UnsignedShort stallMs = (UnsignedShort)(clampLowFirst<Int>(cmdMsg->getStallMs(), 0, 0x7FFF) | (cmdMsg->getScreenshot() ? 0x8000 : 0));
	size += network::writePrimitive(buffer + size, stallMs);
	return size;
}

size_t NetPacketRunAheadMetricsCommandData::readMessage(NetCommandRef &ref, NetPacketBuf buf)
{
	CommandMsg *cmdMsg = static_cast<CommandMsg *>(ref.getCommand());
	const Int slots = GenOnlineNetworkSlotCount();
	Real averageLatency = 0.2f;
	UnsignedShort averageFps = 30;
	Byte cushionMin[MAX_SLOTS];
	UnsignedByte late[MAX_SLOTS];
	UnsignedShort stallMs = 0;
	for (Int slot = 0; slot < MAX_SLOTS; ++slot) {
		cushionMin[slot] = (Byte)-128;
		late[slot] = 0;
	}

	size_t size = 0;
	size += network::readObject(averageLatency, buf.offset(size));
	size += network::readObject(averageFps, buf.offset(size));
	size += network::readBytes(reinterpret_cast<UnsignedByte *>(cushionMin), slots, buf.offset(size));
	size += network::readBytes(late, slots, buf.offset(size));
	size += network::readObject(stallMs, buf.offset(size));

	cmdMsg->setAverageLatency(averageLatency);
	cmdMsg->setAverageFps(averageFps);
	for (Int slot = 0; slot < MAX_SLOTS; ++slot) {
		cmdMsg->setCushionMin(slot, (cushionMin[slot] == -128) ? (Int)CommandMsg::NO_CUSHION : (Int)cushionMin[slot]);
		cmdMsg->setLate(slot, late[slot]);
	}
	cmdMsg->setStallMs(stallMs & 0x7FFF);
	cmdMsg->setScreenshot((stallMs & 0x8000) != 0);

	return size;
}
#else
size_t NetPacketRunAheadMetricsCommandData::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(ref.getCommand());
	FixedData data;
	data.averageLatency = cmdMsg->getAverageLatency();
	data.averageFps = cmdMsg->getAverageFps();
#if defined(GENONLINE)
	for (Int slot = 0; slot < MAX_SLOTS; ++slot) {
		const Int lowest = cmdMsg->getCushionMin(slot);
		data.cushionMin[slot] = (lowest == CommandMsg::NO_CUSHION) ? (Byte)-128 : (Byte)clampLowFirst<Int>(lowest, -127, 127);
		data.late[slot] = (UnsignedByte)clampLowFirst<Int>(cmdMsg->getLate(slot), 0, 255);
	}
	data.stallMs = (UnsignedShort)clampLowFirst<Int>(cmdMsg->getStallMs(), 0, 0x7FFF) | (cmdMsg->getScreenshot() ? 0x8000 : 0);
#endif

	return network::writeObject(buffer, data);
}

size_t NetPacketRunAheadMetricsCommandData::readMessage(NetCommandRef &ref, NetPacketBuf buf)
{
	CommandMsg *cmdMsg = static_cast<CommandMsg *>(ref.getCommand());
	FixedData data;
	data.averageLatency = 0.2f;
	data.averageFps = 30;
#if defined(GENONLINE)
	for (Int slot = 0; slot < MAX_SLOTS; ++slot) {
		data.cushionMin[slot] = (Byte)-128;
		data.late[slot] = 0;
	}
	data.stallMs = 0;
#endif

	size_t size = network::readObject(data, buf);
	cmdMsg->setAverageLatency(data.averageLatency);
	cmdMsg->setAverageFps(data.averageFps);
#if defined(GENONLINE)
	for (Int slot = 0; slot < MAX_SLOTS; ++slot) {
		cmdMsg->setCushionMin(slot, (data.cushionMin[slot] == -128) ? (Int)CommandMsg::NO_CUSHION : (Int)data.cushionMin[slot]);
		cmdMsg->setLate(slot, data.late[slot]);
	}
	cmdMsg->setStallMs(data.stallMs & 0x7FFF);
	cmdMsg->setScreenshot((data.stallMs & 0x8000) != 0);
#endif

	return size;
}
#endif

size_t NetPacketRunAheadMetricsCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	//base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketRunAheadCommand
////////////////////////////////////////////////////////////////////////////////

size_t NetPacketRunAheadCommandData::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(ref.getCommand());
	FixedData data;
	data.runAhead = cmdMsg->getRunAhead();
	data.frameRate = cmdMsg->getFrameRate();

	return network::writeObject(buffer, data);
}

size_t NetPacketRunAheadCommandData::readMessage(NetCommandRef &ref, NetPacketBuf buf)
{
	CommandMsg *cmdMsg = static_cast<CommandMsg *>(ref.getCommand());
	FixedData data;
	data.runAhead = 20;
	data.frameRate = 30;

	size_t size = network::readObject(data, buf);
	cmdMsg->setRunAhead(data.runAhead);
	cmdMsg->setFrameRate(data.frameRate);

	return size;
}

size_t NetPacketRunAheadCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketDestroyPlayerCommand
////////////////////////////////////////////////////////////////////////////////

size_t NetPacketDestroyPlayerCommandData::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(ref.getCommand());
	FixedData data;
	data.playerIndex = cmdMsg->getPlayerIndex();

	return network::writeObject(buffer, data);
}

size_t NetPacketDestroyPlayerCommandData::readMessage(NetCommandRef &ref, NetPacketBuf buf)
{
	CommandMsg *cmdMsg = static_cast<CommandMsg *>(ref.getCommand());
	FixedData data;
	data.playerIndex = 0;

	size_t size = network::readObject(data, buf);
	cmdMsg->setPlayerIndex(data.playerIndex);

	return size;
}

size_t NetPacketDestroyPlayerCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketKeepAliveCommand
////////////////////////////////////////////////////////////////////////////////

size_t NetPacketKeepAliveCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	//base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	//base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketDisconnectKeepAliveCommand
////////////////////////////////////////////////////////////////////////////////

size_t NetPacketDisconnectKeepAliveCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	//base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	//base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketDisconnectPlayerCommand
////////////////////////////////////////////////////////////////////////////////

size_t NetPacketDisconnectPlayerCommandData::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(ref.getCommand());
	FixedData data;
	data.disconnectSlot = cmdMsg->getDisconnectSlot();
	data.disconnectFrame = cmdMsg->getDisconnectFrame();
#if defined(GENONLINE)
#if !RETAIL_COMPATIBLE_NETWORKING
	data.hasSignature = cmdMsg->hasSignature() ? 1 : 0;
	memcpy(data.signature, cmdMsg->getSignature(), sizeof(data.signature));
#endif
#endif

	return network::writeObject(buffer, data);
}

size_t NetPacketDisconnectPlayerCommandData::readMessage(NetCommandRef &ref, NetPacketBuf buf)
{
	CommandMsg *cmdMsg = static_cast<CommandMsg *>(ref.getCommand());
	FixedData data;
	data.disconnectSlot = 0;
	data.disconnectFrame = 0;
#if defined(GENONLINE)
#if !RETAIL_COMPATIBLE_NETWORKING
	data.hasSignature = 0;
	memset(data.signature, 0, sizeof(data.signature));
#endif
#endif

	size_t size = network::readObject(data, buf);
	cmdMsg->setDisconnectSlot(data.disconnectSlot);
	cmdMsg->setDisconnectFrame(data.disconnectFrame);
#if defined(GENONLINE)
#if !RETAIL_COMPATIBLE_NETWORKING
	if (data.hasSignature != 0) {
		cmdMsg->setSignature(data.signature);
	}
#endif
#endif

	return size;
}

size_t NetPacketDisconnectPlayerCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	//base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketRouterQueryCommand
////////////////////////////////////////////////////////////////////////////////

size_t NetPacketRouterQueryCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	//base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	//base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketRouterAckCommand
////////////////////////////////////////////////////////////////////////////////

size_t NetPacketRouterAckCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	//base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	//base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketDisconnectVoteCommand
////////////////////////////////////////////////////////////////////////////////

size_t NetPacketDisconnectVoteCommandData::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(ref.getCommand());
	FixedData data;
	data.slot = cmdMsg->getSlot();
	data.voteFrame = cmdMsg->getVoteFrame();

	return network::writeObject(buffer, data);
}

size_t NetPacketDisconnectVoteCommandData::readMessage(NetCommandRef &ref, NetPacketBuf buf)
{
	CommandMsg *cmdMsg = static_cast<CommandMsg *>(ref.getCommand());
	FixedData data;
	data.slot = 0;
	data.voteFrame = 0;

	size_t size = network::readObject(data, buf);
	cmdMsg->setSlot(data.slot);
	cmdMsg->setVoteFrame(data.voteFrame);

	return size;
}

size_t NetPacketDisconnectVoteCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	//base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketChatCommand
////////////////////////////////////////////////////////////////////////////////

size_t NetPacketChatCommandData::getSize(const NetCommandMsg &msg)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(&msg);
	const Int textLength = std::min<Int>(cmdMsg->getText().getLength(), 255);

	size_t size = 0;
	size += sizeof(UnsignedByte);
	size += textLength * sizeof(UnsignedShort);
	size += sizeof(Int);
	return size;
}

size_t NetPacketChatCommandData::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(ref.getCommand());
	const size_t textLength = std::min<size_t>(cmdMsg->getText().getLength(), 255);

	size_t size = 0;
	size += network::writePrimitive(buffer + size, (UnsignedByte)textLength);
	size += network::writeStringWithoutNull(buffer + size, cmdMsg->getText(), textLength);
	size += network::writePrimitive(buffer + size, (Int)cmdMsg->getPlayerMask());
	return size;
}

size_t NetPacketChatCommandData::readMessage(NetCommandRef &ref, NetPacketBuf buf)
{
	CommandMsg *cmdMsg = static_cast<CommandMsg *>(ref.getCommand());
	UnsignedByte textLength = 0;
	UnicodeString unitext;
	Int playerMask = 0;

	size_t size = 0;
	size += network::readObject(textLength, buf.offset(size));
	size += network::readStringWithoutNull(unitext, textLength, buf.offset(size));
	size += network::readObject(playerMask, buf.offset(size));

	cmdMsg->setText(unitext);
	cmdMsg->setPlayerMask(playerMask);

	return size;
}

size_t NetPacketChatCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketDisconnectChatCommand
////////////////////////////////////////////////////////////////////////////////

size_t NetPacketDisconnectChatCommandData::getSize(const NetCommandMsg &msg)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(&msg);
	const Int textLength = std::min<Int>(cmdMsg->getText().getLength(), 255);

	size_t size = 0;
	size += sizeof(UnsignedByte);
	size += textLength * sizeof(UnsignedShort);
	return size;
}

size_t NetPacketDisconnectChatCommandData::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(ref.getCommand());
	const Int textLength = std::min<Int>(cmdMsg->getText().getLength(), 255);

	size_t size = 0;
	size += network::writePrimitive(buffer + size, (UnsignedByte)textLength);
	size += network::writeStringWithoutNull(buffer + size, cmdMsg->getText(), textLength);
	return size;
}

size_t NetPacketDisconnectChatCommandData::readMessage(NetCommandRef &ref, NetPacketBuf buf)
{
	CommandMsg *cmdMsg = static_cast<CommandMsg *>(ref.getCommand());
	UnsignedByte textLength = 0;
	UnicodeString unitext;

	size_t size = 0;
	size += network::readObject(textLength, buf.offset(size));
	size += network::readStringWithoutNull(unitext, textLength, buf.offset(size));

	cmdMsg->setText(unitext);

	return size;
}

size_t NetPacketDisconnectChatCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	//base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	//base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketGameCommand
////////////////////////////////////////////////////////////////////////////////

size_t NetPacketGameCommandData::getSize(const NetCommandMsg &msg)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(&msg);
	GameMessage *gmsg = cmdMsg->constructGameMessage();
	GameMessageParser *parser = newInstance(GameMessageParser)(gmsg);

	size_t size = 0;

	size += sizeof(Int);
	size += sizeof(UnsignedByte);

	GameMessageParserArgumentType *arg = parser->getFirstArgumentType();
	while (arg != nullptr)
	{
		size += sizeof(UnsignedByte); // argument type
		size += sizeof(UnsignedByte); // argument count

		const GameMessageArgumentDataType type = arg->getType();
		switch (type)
		{
		case ARGUMENTDATATYPE_INTEGER:
			size += arg->getArgCount() * sizeof(Int);
			break;
		case ARGUMENTDATATYPE_REAL:
			size += arg->getArgCount() * sizeof(Real);
			break;
		case ARGUMENTDATATYPE_BOOLEAN:
			size += arg->getArgCount() * sizeof(Bool);
			break;
		case ARGUMENTDATATYPE_OBJECTID:
			size += arg->getArgCount() * sizeof(ObjectID);
			break;
		case ARGUMENTDATATYPE_DRAWABLEID:
			size += arg->getArgCount() * sizeof(DrawableID);
			break;
		case ARGUMENTDATATYPE_TEAMID:
			size += arg->getArgCount() * sizeof(UnsignedInt);
			break;
		case ARGUMENTDATATYPE_LOCATION:
			size += arg->getArgCount() * sizeof(Coord3D);
			break;
		case ARGUMENTDATATYPE_PIXEL:
			size += arg->getArgCount() * sizeof(ICoord2D);
			break;
		case ARGUMENTDATATYPE_PIXELREGION:
			size += arg->getArgCount() * sizeof(IRegion2D);
			break;
		case ARGUMENTDATATYPE_TIMESTAMP:
			size += arg->getArgCount() * sizeof(UnsignedInt);
			break;
		case ARGUMENTDATATYPE_WIDECHAR:
			size += arg->getArgCount() * sizeof(UnsignedShort);
			break;
		}
		arg = arg->getNext();
	}

	deleteInstance(parser);
	deleteInstance(gmsg);

	return size;
}

size_t NetPacketGameCommandData::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(ref.getCommand());
	GameMessage *gmsg = cmdMsg->constructGameMessage();
	GameMessageParser *parser = newInstance(GameMessageParser)(gmsg);

	size_t size = 0;

	size += network::writePrimitive(buffer + size, (Int)gmsg->getType());
	size += network::writePrimitive(buffer + size, (UnsignedByte)parser->getNumTypes());

	GameMessageParserArgumentType *argType = parser->getFirstArgumentType();
	while (argType != nullptr)
	{
		size += network::writePrimitive(buffer + size, (UnsignedByte)argType->getType());
		size += network::writePrimitive(buffer + size, (UnsignedByte)argType->getArgCount());
		argType = argType->getNext();
	}

	const Int numArgs = gmsg->getArgumentCount();
	for (Int i = 0; i < numArgs; ++i)
	{
		GameMessageArgumentDataType type = gmsg->getArgumentDataType(i);
		GameMessageArgumentType arg = *gmsg->getArgument(i);
		switch (type)
		{
		case ARGUMENTDATATYPE_INTEGER:
			size += network::writePrimitive(buffer + size, arg.integer);
			break;
		case ARGUMENTDATATYPE_REAL:
			size += network::writePrimitive(buffer + size, arg.real);
			break;
		case ARGUMENTDATATYPE_BOOLEAN:
			size += network::writePrimitive(buffer + size, arg.boolean);
			break;
		case ARGUMENTDATATYPE_OBJECTID:
			size += network::writePrimitive(buffer + size, arg.objectID);
			break;
		case ARGUMENTDATATYPE_DRAWABLEID:
			size += network::writePrimitive(buffer + size, arg.drawableID);
			break;
		case ARGUMENTDATATYPE_TEAMID:
			size += network::writePrimitive(buffer + size, arg.teamID);
			break;
		case ARGUMENTDATATYPE_LOCATION:
			size += network::writePrimitive(buffer + size, arg.location);
			break;
		case ARGUMENTDATATYPE_PIXEL:
			size += network::writePrimitive(buffer + size, arg.pixel);
			break;
		case ARGUMENTDATATYPE_PIXELREGION:
			size += network::writePrimitive(buffer + size, arg.pixelRegion);
			break;
		case ARGUMENTDATATYPE_TIMESTAMP:
			size += network::writePrimitive(buffer + size, arg.timestamp);
			break;
		case ARGUMENTDATATYPE_WIDECHAR:
			size += network::writePrimitive(buffer + size, network::toWireCodeUnit(arg.wChar));
			break;
		}
	}

	deleteInstance(parser);
	deleteInstance(gmsg);

	return size;
}

size_t NetPacketGameCommandData::readMessage(NetCommandRef &ref, NetPacketBuf buf)
{
	CommandMsg *cmdMsg = static_cast<CommandMsg *>(ref.getCommand());
	GameMessageParser *parser = newInstance(GameMessageParser)();
	Int newType = 0;
	UnsignedByte numArgTypes = 0;

	size_t size = 0;
	size += network::readObject(newType, buf.offset(size));
	size += network::readObject(numArgTypes, buf.offset(size));

	cmdMsg->setGameMessageType(static_cast<GameMessage::Type>(newType));

	Int totalArgCount = 0;
	Int argIndex = 0;

	for (; argIndex < (Int)numArgTypes; ++argIndex)
	{
		UnsignedByte type = (UnsignedByte)ARGUMENTDATATYPE_UNKNOWN;
		UnsignedByte argCount = 0;

		size += network::readObject(type, buf.offset(size));
		size += network::readObject(argCount, buf.offset(size));

		parser->addArgType(static_cast<GameMessageArgumentDataType>(type), argCount);
		totalArgCount += argCount;
	}

	GameMessageParserArgumentType *parserArgType = parser->getFirstArgumentType();
	GameMessageArgumentDataType lastType = ARGUMENTDATATYPE_UNKNOWN;
	Int argsLeftForType = 0;

	if (parserArgType != nullptr)
	{
		lastType = parserArgType->getType();
		argsLeftForType = parserArgType->getArgCount();
	}

	for (argIndex = 0; argIndex < totalArgCount; ++argIndex)
	{
		GameMessageArgumentType arg;
		const size_t sizeBefore = size;

		switch (lastType)
		{
		case ARGUMENTDATATYPE_INTEGER:
			size += network::readObject(arg.integer, buf.offset(size));
			break;
		case ARGUMENTDATATYPE_REAL:
			size += network::readObject(arg.real, buf.offset(size));
			break;
		case ARGUMENTDATATYPE_BOOLEAN:
			size += network::readObject(arg.boolean, buf.offset(size));
			break;
		case ARGUMENTDATATYPE_OBJECTID:
			size += network::readObject(arg.objectID, buf.offset(size));
			break;
		case ARGUMENTDATATYPE_DRAWABLEID:
			size += network::readObject(arg.drawableID, buf.offset(size));
			break;
		case ARGUMENTDATATYPE_TEAMID:
			size += network::readObject(arg.teamID, buf.offset(size));
			break;
		case ARGUMENTDATATYPE_LOCATION:
			size += network::readObject(arg.location, buf.offset(size));
			break;
		case ARGUMENTDATATYPE_PIXEL:
			size += network::readObject(arg.pixel, buf.offset(size));
			break;
		case ARGUMENTDATATYPE_PIXELREGION:
			size += network::readObject(arg.pixelRegion, buf.offset(size));
			break;
		case ARGUMENTDATATYPE_TIMESTAMP:
			size += network::readObject(arg.timestamp, buf.offset(size));
			break;
		case ARGUMENTDATATYPE_WIDECHAR:
		{
			UnsignedShort codeUnit = 0;
			size += network::readObject(codeUnit, buf.offset(size));
			arg.wChar = (WideChar)codeUnit;
			break;
		}
		}

		if (size > sizeBefore)
		{
			cmdMsg->addArgument(lastType, arg);
		}

		--argsLeftForType;

		if (argsLeftForType == 0)
		{
			if (parserArgType == nullptr)
			{
				DEBUG_CRASH(("parserArgType was null when it shouldn't have been."));
				break;
			}

			parserArgType = parserArgType->getNext();
			// parserArgType is allowed to be null here
			if (parserArgType != nullptr)
			{
				argsLeftForType = parserArgType->getArgCount();
				lastType = parserArgType->getType();
			}
		}
	}

	deleteInstance(parser);

	return size;
}

size_t NetPacketGameCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketWrapperCommand
////////////////////////////////////////////////////////////////////////////////

size_t NetPacketWrapperCommandData::getSize(const NetCommandMsg &msg)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(&msg);

	size_t size = 0;
	size += sizeof(FixedData);
	size += cmdMsg->getDataLength();
	return size;
}

size_t NetPacketWrapperCommandData::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(ref.getCommand());
	FixedData data;
	data.wrappedCommandId = cmdMsg->getWrappedCommandID();
	data.chunkNumber = cmdMsg->getChunkNumber();
	data.numChunks = cmdMsg->getNumChunks();
	data.totalDataLength = cmdMsg->getTotalDataLength();
	data.dataLength = cmdMsg->getDataLength();
	data.dataOffset = cmdMsg->getDataOffset();

	size_t size = 0;
	size += network::writeObject(buffer + size, data);
	size += network::writeBytes(buffer + size, cmdMsg->getData(), cmdMsg->getDataLength());
	return size;
}

size_t NetPacketWrapperCommandData::readMessage(NetCommandRef &ref, NetPacketBuf buf)
{
	CommandMsg *cmdMsg = static_cast<CommandMsg *>(ref.getCommand());
	FixedData data;
	data.wrappedCommandId = 0;
	data.chunkNumber = 0;
	data.numChunks = 0;
	data.totalDataLength = 0;
	data.dataLength = 0;
	data.dataOffset = 0;

	size_t size = 0;
	size += network::readObject(data, buf.offset(size));

	NetCommandDataChunk dataChunk(data.dataLength);
	size += network::readBytes(dataChunk.data(), dataChunk.size(), buf.offset(size));

	cmdMsg->setWrappedCommandID(data.wrappedCommandId);
	cmdMsg->setChunkNumber(data.chunkNumber);
	cmdMsg->setNumChunks(data.numChunks);
	cmdMsg->setTotalDataLength(data.totalDataLength);
	cmdMsg->setDataOffset(data.dataOffset);
	cmdMsg->setData(dataChunk);

	return size;
}

size_t NetPacketWrapperCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	//base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketFileCommand
////////////////////////////////////////////////////////////////////////////////

size_t NetPacketFileCommandData::getSize(const NetCommandMsg &msg)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(&msg);

	size_t size = 0;
	size += cmdMsg->getPortableFilename().getByteCount() + 1;
	size += sizeof(UnsignedInt);
	size += cmdMsg->getFileLength();
	return size;
}

size_t NetPacketFileCommandData::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(ref.getCommand());

	size_t size = 0;
	size += network::writeStringWithNull(buffer + size, cmdMsg->getPortableFilename());
	size += network::writePrimitive(buffer + size, (UnsignedInt)cmdMsg->getFileLength());
	size += network::writeBytes(buffer + size, cmdMsg->getFileData(), cmdMsg->getFileLength());
	return size;
}

size_t NetPacketFileCommandData::readMessage(NetCommandRef &ref, NetPacketBuf buf)
{
	CommandMsg *cmdMsg = static_cast<CommandMsg *>(ref.getCommand());
	AsciiString filename;
	UnsignedInt dataLength = 0;

	size_t size = 0;
	size += network::readStringWithNull(filename, _MAX_PATH, buf.offset(size));
	size += network::readObject(dataLength, buf.offset(size));

	NetCommandDataChunk dataChunk(dataLength);
	size += network::readBytes(dataChunk.data(), dataChunk.size(), buf.offset(size));

	cmdMsg->setPortableFilename(filename);
	cmdMsg->setFileData(dataChunk);

	return size;
}

size_t NetPacketFileCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	//base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketFileAnnounceCommand
////////////////////////////////////////////////////////////////////////////////

size_t NetPacketFileAnnounceCommandData::getSize(const NetCommandMsg &msg)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(&msg);

	size_t size = 0;
	size += cmdMsg->getPortableFilename().getByteCount() + 1;
	size += sizeof(UnsignedShort);
#if defined(GENONLINE)
	size += GenOnlineSlotMaskBytes(GenOnlineNetworkSlotCount());
#else
	size += sizeof(UnsignedByte);
#endif
	return size;
}

size_t NetPacketFileAnnounceCommandData::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(ref.getCommand());

	size_t size = 0;
	size += network::writeStringWithNull(buffer + size, cmdMsg->getPortableFilename());
	size += network::writePrimitive(buffer + size, (UnsignedShort)cmdMsg->getFileID());
#if defined(GENONLINE)
	size += GenOnlineWriteSlotMask(buffer + size, cmdMsg->getPlayerMask(), GenOnlineNetworkSlotCount());
#else
	size += network::writePrimitive(buffer + size, (UnsignedByte)cmdMsg->getPlayerMask());
#endif
	return size;
}

size_t NetPacketFileAnnounceCommandData::readMessage(NetCommandRef &ref, NetPacketBuf buf)
{
	CommandMsg *cmdMsg = static_cast<CommandMsg *>(ref.getCommand());
	AsciiString filename;
	UnsignedShort fileID = 0;
	SlotMaskType playerMask = 0;

	size_t size = 0;
	size += network::readStringWithNull(filename, _MAX_PATH, buf.offset(size));
	size += network::readObject(fileID, buf.offset(size));
#if defined(GENONLINE)
	const NetPacketBuf maskBuf = buf.offset(size);
	size += GenOnlineReadSlotMask(playerMask, maskBuf.data(), maskBuf.size(), GenOnlineNetworkSlotCount());
#else
	size += network::readObject(playerMask, buf.offset(size));
#endif

	cmdMsg->setPortableFilename(filename);
	cmdMsg->setFileID(fileID);
	cmdMsg->setPlayerMask(playerMask);

	return size;
}

size_t NetPacketFileAnnounceCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	//base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketFileProgressCommand
////////////////////////////////////////////////////////////////////////////////

size_t NetPacketFileProgressCommandData::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(ref.getCommand());
	FixedData data;
	data.fileId = cmdMsg->getFileID();
	data.progress = cmdMsg->getProgress();

	return network::writeObject(buffer, data);
}

size_t NetPacketFileProgressCommandData::readMessage(NetCommandRef &ref, NetPacketBuf buf)
{
	CommandMsg *cmdMsg = static_cast<CommandMsg *>(ref.getCommand());
	FixedData data;
	data.fileId = 0;
	data.progress = 0;

	size_t size = network::readObject(data, buf);
	cmdMsg->setFileID(data.fileId);
	cmdMsg->setProgress(data.progress);

	return size;
}

size_t NetPacketFileProgressCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	//base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketProgressCommand
////////////////////////////////////////////////////////////////////////////////

size_t NetPacketProgressCommandData::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(ref.getCommand());
	FixedData data;
	data.percentage = cmdMsg->getPercentage();

	return network::writeObject(buffer, data);
}

size_t NetPacketProgressCommandData::readMessage(NetCommandRef &ref, NetPacketBuf buf)
{
	CommandMsg *cmdMsg = static_cast<CommandMsg *>(ref.getCommand());
	FixedData data;
	data.percentage = 0;

	size_t size = network::readObject(data, buf);
	cmdMsg->setPercentage(data.percentage);

	return size;
}

size_t NetPacketProgressCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	//base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	//base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketLoadCompleteCommand
////////////////////////////////////////////////////////////////////////////////

size_t NetPacketLoadCompleteCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	//base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketTimeOutGameStartCommand
////////////////////////////////////////////////////////////////////////////////

size_t NetPacketTimeOutGameStartCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	//base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketDisconnectFrameCommand
////////////////////////////////////////////////////////////////////////////////

size_t NetPacketDisconnectFrameCommandData::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(ref.getCommand());
	FixedData data;
	data.disconnectFrame = cmdMsg->getDisconnectFrame();

	return network::writeObject(buffer, data);
}

size_t NetPacketDisconnectFrameCommandData::readMessage(NetCommandRef &ref, NetPacketBuf buf)
{
	CommandMsg *cmdMsg = static_cast<CommandMsg *>(ref.getCommand());
	FixedData data;
	data.disconnectFrame = 0;

	size_t size = network::readObject(data, buf);
	cmdMsg->setDisconnectFrame(data.disconnectFrame);

	return size;
}

size_t NetPacketDisconnectFrameCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	//base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketDisconnectScreenOffCommand
////////////////////////////////////////////////////////////////////////////////

size_t NetPacketDisconnectScreenOffCommandData::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(ref.getCommand());
	FixedData data;
	data.newFrame = cmdMsg->getNewFrame();

	return network::writeObject(buffer, data);
}

size_t NetPacketDisconnectScreenOffCommandData::readMessage(NetCommandRef &ref, NetPacketBuf buf)
{
	CommandMsg *cmdMsg = static_cast<CommandMsg *>(ref.getCommand());
	FixedData data;
	data.newFrame = 0;

	size_t size = network::readObject(data, buf);
	cmdMsg->setNewFrame(data.newFrame);

	return size;
}

size_t NetPacketDisconnectScreenOffCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	//base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}

////////////////////////////////////////////////////////////////////////////////
// NetPacketFrameResendRequestCommand
////////////////////////////////////////////////////////////////////////////////

size_t NetPacketFrameResendRequestCommandData::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(ref.getCommand());
	FixedData data;
	data.frameToResend = cmdMsg->getFrameToResend();

	return network::writeObject(buffer, data);
}

size_t NetPacketFrameResendRequestCommandData::readMessage(NetCommandRef &ref, NetPacketBuf buf)
{
	CommandMsg *cmdMsg = static_cast<CommandMsg *>(ref.getCommand());
	FixedData data;
	data.frameToResend = 0;

	size_t size = network::readObject(data, buf);
	cmdMsg->setFrameToResend(data.frameToResend);

	return size;
}

size_t NetPacketFrameResendRequestCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	//base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}
#if defined(GENONLINE)

size_t NetPacketSignedFrameCommandData::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(ref.getCommand());
	FixedData data;
	data.commandCount = cmdMsg->getCommandCount();
	memcpy(data.signature, cmdMsg->getSignature(), NET_SIGNATURE_SIZE);

	return network::writeObject(buffer, data);
}

size_t NetPacketSignedFrameCommandData::readMessage(NetCommandRef &ref, NetPacketBuf buf)
{
	CommandMsg *cmdMsg = static_cast<CommandMsg *>(ref.getCommand());
	FixedData data;
	memset(&data, 0, sizeof(data));

	size_t size = network::readObject(data, buf);
	cmdMsg->setCommandCount(data.commandCount);
	cmdMsg->setSignature(data.signature);

	return size;
}

size_t NetPacketSignedFrameCommandData::readIntoFrame(NetFrameCommandMsg *frameMsg, NetPacketBuf buf)
{
	FixedData data;
	memset(&data, 0, sizeof(data));

	size_t size = network::readObject(data, buf);
	frameMsg->setCommandCount(data.commandCount);
	frameMsg->setSignature(data.signature);

	return size;
}

size_t NetPacketSignedFrameCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	base.frame.frame = msg->getExecutionFrame();
	base.playerId.playerId = msg->getPlayerID();
	base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}

size_t NetPacketSignaturesCommandData::getSize(const NetCommandMsg &msg)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(&msg);
	return sizeof(UnsignedByte) + cmdMsg->getEntryCount() * sizeof(Entry);
}

size_t NetPacketSignaturesCommandData::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const CommandMsg *cmdMsg = static_cast<const CommandMsg *>(ref.getCommand());

	size_t size = 0;
	size += network::writePrimitive(buffer + size, (UnsignedByte)cmdMsg->getEntryCount());
	for (Int i = 0; i < cmdMsg->getEntryCount(); ++i)
	{
		size += network::writeObject(buffer + size, cmdMsg->getEntry(i));
	}
	return size;
}

size_t NetPacketSignaturesCommandData::readMessage(NetCommandRef &ref, NetPacketBuf buf)
{
	CommandMsg *cmdMsg = static_cast<CommandMsg *>(ref.getCommand());
	UnsignedByte count = 0;

	size_t size = 0;
	size += network::readObject(count, buf.offset(size));
	for (Int i = 0; i < (Int)count; ++i)
	{
		Entry entry;
		memset(&entry, 0, sizeof(entry));
		const size_t read = network::readObject(entry, buf.offset(size));
		if (read < sizeof(entry))
		{
			break;
		}
		size += read;
		cmdMsg->addEntry(entry.frame, entry.commandId, entry.signature);
	}
	return size;
}

size_t NetPacketSignaturesCommandBase::copyBytes(UnsignedByte *buffer, const NetCommandRef &ref)
{
	const NetCommandMsg *msg = ref.getCommand();
	CommandBase base;
	base.commandType.commandType = msg->getNetCommandType();
	base.relay.relay = ref.getRelay();
	base.playerId.playerId = msg->getPlayerID();
	base.commandId.commandId = msg->getID();

	return network::writeCommandBase(buffer, base, ref.getRelay());
}
#endif
