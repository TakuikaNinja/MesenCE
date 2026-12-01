#pragma once
#include "pch.h"
#include "NES/Mappers/Nintendo/MMC1.h"
#include "NES/NesConsole.h"
#include "NES/NesMemoryManager.h"
#include "Utilities/Serializer.h"
#include "Utilities/FolderUtilities.h"

class FnsMmc1 : public MMC1
{
private:
	vector<uint8_t> _kanjiRomData;
	MirroringType _mirroringSelect = MirroringType::Vertical;
	uint8_t _kanjiRomPos = 0;
	uint8_t _kanjiRomBank = 0;
	uint8_t _chrRamBank = 0;
	bool _workRamEnable1 = true;
	bool _workRamEnable2 = false;
	bool _irqPending = false;
	uint16_t _irqReloadValue = 0;
	uint16_t _irqCounter = 0;
	bool _irqEnabled = false;
	bool _irqRepeatEnabled = false;

public:
	bool AllowRegisterRead() override { return true; }
	bool EnableCpuClockHook() override { return true; }

	void InitMapper() override
	{
		MMC1::InitMapper();

		RemoveRegisterRange(0x8000, 0xFFFF, MemoryOperation::Read);
		AddRegisterRange(0x40A0, 0x40C0, MemoryOperation::Any);
		AddRegisterRange(0x5000, 0x5FFF, MemoryOperation::Read);

		VirtualFile chrData(FolderUtilities::CombinePath(FolderUtilities::GetFirmwareFolder(), "lh5323m1.bin"));
		if(chrData.IsValid()) {
			chrData.ReadFile(_kanjiRomData);
		} else {
			_kanjiRomData.resize(256 * 1024);
		}
	}

	void ProcessCpuClock() override
	{
		BaseProcessCpuClock();
		//Timer IRQ similar to FDS, but free-running & asserts IRQ when it *reaches* 0?
		//"Observed rollover of cycle counter to $FFFF with repeat flag = 0 and auto-reload when flag = 1."
		//TODO: verify counter behaviour
		if(_irqCounter == 0) {
			if(_irqRepeatEnabled) {
				_irqCounter = _irqReloadValue;
			} else {
				_irqCounter = 0xFFFF;
			}
		} else {
			_irqCounter--;
			_irqPending |= _irqCounter == 0;
		}
		if(_irqEnabled && _irqPending) {
			_console->GetCpu()->SetIrqSource(IRQSource::External);
		}
	}

	void WriteRegister(uint16_t addr, uint8_t value) override
	{
		if(addr < 0x6000) {
			switch(addr) {
				case 0x40A6:
					_irqReloadValue = (_irqReloadValue & 0xFF00) | value;
					break;

				case 0x40A7:
					_irqReloadValue = (_irqReloadValue & 0x00FF) | (value << 8);
					break;

				case 0x40A8:
					_irqRepeatEnabled = value & 0x01;
					_irqEnabled = value & 0x02;
					//"Writing anything to this register resets the cycle counter to the reload value."
					_irqCounter = _irqReloadValue;
					//"Observed writing $02 makes /IRQ go low, $00 makes /IRQ go high."
					//TODO: that would only make sense if a pending flag isn't being updated on reload?
					if(!_irqEnabled) {
						_irqPending = false;
						_console->GetCpu()->ClearIrqSource(IRQSource::External);
					}
					break;

				case 0x40AD:
					_mirroringSelect = value & 0x80 ? MirroringType::Horizontal : MirroringType::Vertical;
					UpdateState();
					break;

				case 0x40AE:
					_workRamEnable1 = value & 0x01;
					UpdateState();
					break;

				case 0x40B0:
					_kanjiRomBank = value & 0x01;
					break;

				case 0x40C0:
					_workRamEnable2 = value & 0x01;
					_chrRamBank = (value & 0x08) >> 3;
					UpdateState();
					break;
			}
		} else {
			MMC1::WriteRegister(addr, value);
		}
	}

	uint8_t ReadRegister(uint16_t addr) override
	{
		if(addr < 0x5000) {
			uint8_t value = _console->GetMemoryManager()->GetOpenBus();
			switch(addr) {
				case 0x40A2:
					//"Reading this register acknowledges /IRQ."
					//TODO: possibly multiple IRQ sources?
					value = _irqPending ? 0x01 : 0x00;
					_irqPending = false;
					_console->GetCpu()->ClearIrqSource(IRQSource::External);
					break;

				//"Reading [$40A6-$40A7] gives the present value of the counter."
				case 0x40A6: return _irqCounter & 0x00FF;
				case 0x40A7: return (_irqCounter & 0xFF00) >> 8;
				case 0x40B0: _kanjiRomPos = 0; break;
				case 0x40C0: return 0x80;
				default: break;
			}
			return value;
		} else if(addr < 0x6000) {
			uint8_t value = _kanjiRomData[(_kanjiRomBank ? 0x20000 : 0) | ((addr & 0xFFF) << 5) | _kanjiRomPos];
			_kanjiRomPos = (_kanjiRomPos + 1) & 0x1F;
			return value;
		} else {
			return MMC1::ReadRegister(addr);
		}
	}

	void UpdateState() override
	{
		MMC1::UpdateState();
		SetMirroringType(_mirroringSelect);
		SetPpuMemoryMapping(0x0000, 0x1FFF, ChrMemoryType::ChrRam, _chrRamBank ? 0x2000 : 0, MemoryAccessType::ReadWrite);
		if(_workRamEnable1 && _workRamEnable2) {
			SetCpuMemoryMapping(0x6000, 0x7FFF, PrgMemoryType::WorkRam, 0, MemoryAccessType::ReadWrite);
		}
	}

	void Serialize(Serializer& s) override
	{
		MMC1::Serialize(s);
		SV(_mirroringSelect);
		SV(_kanjiRomPos);
		SV(_kanjiRomBank);
		SV(_chrRamBank);
		SV(_workRamEnable1);
		SV(_workRamEnable2);
		SV(_irqPending);
		SV(_irqReloadValue);
		SV(_irqCounter);
		SV(_irqEnabled);
		SV(_irqRepeatEnabled);
	}
};
