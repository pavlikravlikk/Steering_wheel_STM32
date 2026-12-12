import React from 'react';
import { InputsPanel } from '../dashboard/InputsPanel';
import { TelemetryScope } from '../dashboard/TelemetryScope';
import { WheelHero } from '../dashboard/WheelHero';

export const DashboardTab: React.FC = () => {
  return (
    <div className="space-y-4">
      <div className="grid grid-cols-1 gap-4 xl:grid-cols-12">
        <div className="xl:col-span-5">
          <WheelHero />
        </div>
        <div className="flex xl:col-span-7">
          <div className="flex w-full flex-col [&>div]:flex-1">
            <TelemetryScope />
          </div>
        </div>
      </div>

      <InputsPanel />
    </div>
  );
};
